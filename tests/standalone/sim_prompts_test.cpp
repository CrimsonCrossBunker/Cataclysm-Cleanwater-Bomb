#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sim/prompts/prompt_port_registry.h"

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

} // namespace

int main()
{
    test_non_interactive_defaults();
    test_scripted_driver_and_scoping();
    test_mock_port_registration_and_override();
    return 0;
}
