#include <cassert>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "legacy_frontends/ui_prompt_hook.h"

namespace
{

void test_inactive_hook_behavior()
{
    assert( !ccb::core::has_active_ui_prompt_hook() );

    const ccb::core::ui_prompt_decision dec = ccb::core::dispatch_ui_prompt( ccb::core::ui_prompt_call{
        ccb::core::ui_prompt_kind::confirm_yn,
        "test",
        "Title",
        "Message",
        {},
        true,
        "",
        0.0
    } );
    assert( !dec.handled );

    assert( !ccb::core::try_headless_confirm_yn( "test", "Proceed?" ).has_value() );
    assert( !ccb::core::try_headless_choose( "test", "Pick", {
        { 1, "a", "A", true }
    } ).has_value() );
    assert( !ccb::core::try_headless_notify_popup( "test", "Hello" ) );
    assert( !ccb::core::try_headless_text_input( "test", "Name", "def" ).has_value() );
    assert( !ccb::core::try_headless_number_input( "test", "Count", 5.0 ).has_value() );
}

void test_scoped_raii_nesting()
{
    assert( !ccb::core::has_active_ui_prompt_hook() );
    ccb::core::scripted_ui_prompt_handler outer( ccb::core::ui_prompt_fallback_policy::accept_default );
    ccb::core::scripted_ui_prompt_handler inner( ccb::core::ui_prompt_fallback_policy::cancel );

    {
        ccb::core::scoped_ui_prompt_hook outer_scope( &outer );
        assert( ccb::core::has_active_ui_prompt_hook() );
        const std::optional<bool> outer_res1 = ccb::core::try_headless_confirm_yn( "outer", "Q1" );
        assert( outer_res1.has_value() && *outer_res1 );

        {
            ccb::core::scoped_ui_prompt_hook inner_scope( &inner );
            assert( ccb::core::has_active_ui_prompt_hook() );
            const std::optional<bool> inner_res = ccb::core::try_headless_confirm_yn( "inner", "Q2" );
            assert( inner_res.has_value() && !*inner_res );
        }

        assert( ccb::core::has_active_ui_prompt_hook() );
        {
            ccb::core::scoped_ui_prompt_hook null_scope( nullptr );
            assert( !ccb::core::has_active_ui_prompt_hook() );
        }
        assert( ccb::core::has_active_ui_prompt_hook() );
        const std::optional<bool> outer_res2 = ccb::core::try_headless_confirm_yn( "outer", "Q3" );
        assert( outer_res2.has_value() && *outer_res2 );
    }

    assert( !ccb::core::has_active_ui_prompt_hook() );
    assert( outer.audit_log().size() == 2 );
    assert( inner.audit_log().size() == 1 );
}

void test_cancel_policy()
{
    ccb::core::scripted_ui_prompt_handler handler( ccb::core::ui_prompt_fallback_policy::cancel );
    assert( handler.fallback_policy() == ccb::core::ui_prompt_fallback_policy::cancel );
    ccb::core::scoped_ui_prompt_hook hook( &handler );

    const std::optional<bool> yn = ccb::core::try_headless_confirm_yn( "src_yn", "Confirm?" );
    assert( yn.has_value() && !*yn );

    const ccb::core::ui_prompt_decision ynq = ccb::core::dispatch_ui_prompt( {
        ccb::core::ui_prompt_kind::confirm_ynq,
        "src_ynq",
        "",
        "Quit?",
        {
            { 0, "YES", "Yes", true },
            { 1, "NO", "No", true },
            { 2, "QUIT", "Quit", true }
        },
        true,
        "",
        0.0
    } );
    assert( ynq.handled && ynq.cancelled && !ynq.accepted && ynq.selected_retval == -1 );

    const std::optional<int> chosen = ccb::core::try_headless_choose( "src_choose", "Pick", {
        { 10, "opt_a", "Option A", true }
    }, false );
    assert( chosen.has_value() && *chosen == -1 );

    assert( ccb::core::try_headless_notify_popup( "src_popup", "Notice" ) );

    assert( !ccb::core::try_headless_text_input( "src_text", "Name", "abc" ).has_value() );
    assert( !ccb::core::try_headless_number_input( "src_num", "Amount", 12.5 ).has_value() );

    const auto &audit = handler.audit_log();
    assert( audit.size() == 6 );
    assert( audit[3].kind == ccb::core::ui_prompt_kind::popup_info );
    assert( !audit[3].cancelled && audit[3].accepted );
    assert( audit[0].seq == 1 && audit[5].seq == 6 );
}

void test_accept_default_and_first_enabled_policies()
{
    ccb::core::scripted_ui_prompt_handler handler(
        ccb::core::ui_prompt_fallback_policy::accept_default );
    ccb::core::scoped_ui_prompt_hook hook( &handler );

    const std::optional<bool> yn = ccb::core::try_headless_confirm_yn( "yn", "Sure?" );
    assert( yn.has_value() && *yn );

    const ccb::core::ui_prompt_decision ynq = ccb::core::dispatch_ui_prompt( {
        ccb::core::ui_prompt_kind::confirm_ynq, "ynq", "", "Save?", {}, true, "", 0.0
    } );
    assert( ynq.handled && !ynq.cancelled && ynq.accepted && ynq.selected_id == "YES" );

    const std::optional<int> chosen = ccb::core::try_headless_choose( "choose", "Pick", {
        { 1, "disabled", "Disabled", false },
        { 42, "second", "Second", true }
    } );
    assert( chosen.has_value() && *chosen == 42 );

    const std::optional<int> none_enabled = ccb::core::try_headless_choose( "choose_none", "Pick", {
        { 1, "disabled", "Disabled", false }
    } );
    assert( none_enabled.has_value() && *none_enabled == -1 );

    const std::optional<std::string> text =
        ccb::core::try_headless_text_input( "text", "Title", "default_val" );
    assert( text.has_value() && *text == "default_val" );

    const std::optional<double> num =
        ccb::core::try_headless_number_input( "num", "Title", 3.5 );
    assert( num.has_value() && std::abs( *num - 3.5 ) < 1e-9 );

    assert( ccb::core::try_headless_notify_popup( "popup", "Info" ) );

    handler.set_fallback_policy( ccb::core::ui_prompt_fallback_policy::first_enabled );
    assert( handler.fallback_policy() == ccb::core::ui_prompt_fallback_policy::first_enabled );

    const std::optional<int> fe_chosen = ccb::core::try_headless_choose( "fe_choose", "Pick", {
        { 7, "off", "Off", false },
        { 9, "on", "On", true }
    } );
    assert( fe_chosen.has_value() && *fe_chosen == 9 );

    const std::optional<std::string> fe_text =
        ccb::core::try_headless_text_input( "fe_text", "Title", "keep_me" );
    assert( fe_text.has_value() && *fe_text == "keep_me" );

    const std::optional<double> fe_num =
        ccb::core::try_headless_number_input( "fe_num", "Title", -7.0 );
    assert( fe_num.has_value() && std::abs( *fe_num - ( -7.0 ) ) < 1e-9 );
}

void test_scripted_queue_and_audit()
{
    ccb::core::scripted_ui_prompt_handler handler( ccb::core::ui_prompt_fallback_policy::cancel );
    ccb::core::scoped_ui_prompt_hook hook( &handler );

    handler.enqueue_decision( ccb::core::ui_prompt_decision{
        false, false, true, -1, "", "", 0.0
    } );
    handler.enqueue_decision( ccb::core::ui_prompt_decision{
        true, false, true, -1, "opt_b", "", 0.0
    } );
    handler.enqueue_decision( ccb::core::ui_prompt_decision{
        true, false, true, -1, "", "typed_text", 0.0
    } );
    handler.enqueue_decision( ccb::core::ui_prompt_decision{
        true, false, true, -1, "", "", 99.25
    } );
    assert( handler.pending_queue_size() == 4 );

    const std::optional<bool> q_yn = ccb::core::try_headless_confirm_yn( "q1", "Go?" );
    assert( q_yn.has_value() && *q_yn );
    assert( handler.pending_queue_size() == 3 );

    const std::optional<int> q_choose = ccb::core::try_headless_choose( "q2", "Menu", {
        { 100, "opt_a", "A", true },
        { 200, "opt_b", "B", true }
    } );
    assert( q_choose.has_value() && *q_choose == 200 );
    assert( handler.pending_queue_size() == 2 );

    const std::optional<std::string> q_text =
        ccb::core::try_headless_text_input( "q3", "Input", "def" );
    assert( q_text.has_value() && *q_text == "typed_text" );

    const std::optional<double> q_num =
        ccb::core::try_headless_number_input( "q4", "Num", 1.0 );
    assert( q_num.has_value() && std::abs( *q_num - 99.25 ) < 1e-9 );
    assert( handler.pending_queue_size() == 0 );

    // Queue exhausted -> falls back to cancel
    const std::optional<bool> fallback_yn = ccb::core::try_headless_confirm_yn( "q5", "After?" );
    assert( fallback_yn.has_value() && !*fallback_yn );

    handler.enqueue_decision( ccb::core::ui_prompt_decision{
        true, false, true, 1, "unused", "", 0.0
    } );
    assert( handler.pending_queue_size() == 1 );
    handler.clear_queue();
    assert( handler.pending_queue_size() == 0 );

    const auto &audit = handler.audit_log();
    assert( audit.size() == 5 );
    assert( audit[0].source == "q1" );
    assert( audit[0].message == "Go?" );
    assert( audit[0].accepted && !audit[0].cancelled );
    assert( audit[1].source == "q2" );
    assert( audit[1].title == "Menu" );
    assert( audit[1].option_count == 2 );
    assert( audit[1].selected_id == "opt_b" );
    assert( audit[4].cancelled && !audit[4].accepted );

    handler.clear_audit();
    assert( handler.audit_log().empty() );
}

} // namespace

int main()
{
    test_inactive_hook_behavior();
    test_scoped_raii_nesting();
    test_cancel_policy();
    test_accept_default_and_first_enabled_policies();
    test_scripted_queue_and_audit();
    return 0;
}
