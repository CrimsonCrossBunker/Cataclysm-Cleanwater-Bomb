#include <memory>
#include <string>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/player_activity.h"
#include "activities/travel_activity.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/char_movement_ops.h"
#include "domains/combat/combat_internal.h"
#include "domains/game/action.h"
#include "domains/game/world_ops.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/options.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#if defined(TILES)
    #include "legacy_frontends/sdl/sdltiles_android_async.h"
#endif
#include "player_helpers.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

TEST_CASE( "input_context_activation_preserves_later_contexts", "[input]" )
{
    input_context_stack_impl stack;
    input_context menu( "MAIN_MENU" );
    input_context tab( "CHARACTER_CREATION" );
    auto menu_handle = std::make_shared<input_context_handle>( input_context_handle{ &menu } );
    auto activation = std::make_shared<input_context_handle>( input_context_handle{ &menu } );
    auto tab_handle = std::make_shared<input_context_handle>( input_context_handle{ &tab } );
    stack.push( menu_handle );
    stack.push( activation );
    stack.push( tab_handle );
    REQUIRE( stack.back() == &tab );

    // A persistent context may have been created while the menu was active.
    // Ending that activation must remove its own entry, not the newer context.
    stack.remove( activation );
    CHECK( stack.back() == &tab );
    tab_handle.reset();
    CHECK( stack.back() == &menu );
    menu_handle.reset();
    CHECK( stack.back() == nullptr );
}

TEST_CASE( "gameplay_default_mode_stays_on_top_across_wait_polls", "[input]" )
{
    input_context_stack_impl stack;
    std::shared_ptr<input_context_handle> menu_handle;
    input_context menu( "MAIN_MENU" );
    menu_handle = std::make_shared<input_context_handle>( input_context_handle{ &menu } );
    stack.push( menu_handle );
    // Destroying the menu before entering gameplay ensures MAIN_MENU never surfaces during waits.
    menu_handle.reset();

    input_context persistent_default( "DEFAULTMODE" );
    auto persistent_handle =
        std::make_shared<input_context_handle>( input_context_handle{ &persistent_default } );
    stack.push( persistent_handle );
    REQUIRE( stack.back() == &persistent_default );

    {
        input_context poll_default( "DEFAULTMODE" );
        auto poll_handle =
            std::make_shared<input_context_handle>( input_context_handle{ &poll_default } );
        stack.push( poll_handle );
        CHECK( stack.back() == &poll_default );
        stack.remove( poll_handle );
    }
    CHECK( stack.back() == &persistent_default );

    {
        input_context modal( "YESNO" );
        auto modal_handle =
            std::make_shared<input_context_handle>( input_context_handle{ &modal } );
        stack.push( modal_handle );
        CHECK( stack.back() == &modal );
        stack.remove( modal_handle );
    }
    CHECK( stack.back() == &persistent_default );

#if defined(__ANDROID__) || defined(TILES)
    input_context global_default( "DEFAULTMODE" );
    input_context::scoped_activation active_default( global_default );
    REQUIRE( input_context::input_context_stack.back() == &global_default );
    {
        input_context poll_ctxt( "DEFAULTMODE" );
        CHECK( input_context::input_context_stack.back() == &poll_ctxt );
    }
    CHECK( input_context::input_context_stack.back() == &global_default );
    {
        input_context yesno_ctxt( "YESNO" );
        CHECK( input_context::input_context_stack.back() == &yesno_ctxt );
    }
    CHECK( input_context::input_context_stack.back() == &global_default );
#endif
}

TEST_CASE( "detached_default_mode_template_does_not_pollute_input_context_stack", "[input]" )
{
#if defined(__ANDROID__) || defined(TILES)
    input_context menu_ctxt( "MAIN_MENU" );
    input_context::scoped_activation active_menu( menu_ctxt );
    REQUIRE( input_context::input_context_stack.back() == &menu_ctxt );

    input_context detached( "DEFAULTMODE", keyboard_mode::keycode, /*register_on_stack=*/false );
    ( void )detached;
    CHECK( input_context::input_context_stack.back() == &menu_ctxt );

    ( void )get_default_mode_input_context_for_mode( false );
    ( void )get_default_mode_input_context_for_mode( true );
    ( void )get_default_mode_input_context();
    CHECK( input_context::input_context_stack.back() == &menu_ctxt );
#endif
}

TEST_CASE( "instant_toggle_actions_classify_nonmodal_without_blocking", "[input]" )
{
    CHECK( is_hot_sim_only_gameplay_action( ACTION_TOGGLE_SAFEMODE ) );
    CHECK( is_hot_sim_only_gameplay_action( ACTION_IGNORE_ENEMY ) );
    CHECK( is_hot_sim_only_gameplay_action( ACTION_TOGGLE_THIEF_MODE ) );
    CHECK_FALSE( is_hot_sim_only_gameplay_action( ACTION_TOGGLE_AUTO_FORAGING ) );
    CHECK_FALSE( is_hot_sim_only_gameplay_action( ACTION_INVENTORY ) );
    CHECK_FALSE( is_hot_sim_only_gameplay_action( ACTION_MAIN_MENU ) );

    CHECK( is_nonmodal_instant_gameplay_action( ACTION_TOGGLE_AUTO_FORAGING ) );
    CHECK( is_nonmodal_instant_gameplay_action( ACTION_TOGGLE_AUTO_FEATURES ) );
    CHECK( is_nonmodal_instant_gameplay_action( ACTION_TOGGLE_AUTO_PULP_BUTCHER ) );
    CHECK( is_nonmodal_instant_gameplay_action( ACTION_TOGGLE_AUTO_MINING ) );
    CHECK( is_nonmodal_instant_gameplay_action( ACTION_TOGGLE_AUTO_PICKUP ) );
    CHECK( is_nonmodal_instant_gameplay_action( ACTION_TOGGLE_AUTOSAFE ) );
    CHECK( is_nonmodal_instant_gameplay_action( ACTION_TOGGLE_PREVENT_OCCLUSION ) );
    CHECK( is_nonmodal_instant_gameplay_action( ACTION_TOGGLE_SAFEMODE ) );
    CHECK( is_nonmodal_instant_gameplay_action( ACTION_IGNORE_ENEMY ) );
    CHECK( is_nonmodal_instant_gameplay_action( ACTION_TOGGLE_THIEF_MODE ) );

    CHECK_FALSE( is_nonmodal_instant_gameplay_action( ACTION_INVENTORY ) );
    CHECK_FALSE( is_nonmodal_instant_gameplay_action( ACTION_MAIN_MENU ) );
    CHECK_FALSE( is_nonmodal_instant_gameplay_action( ACTION_OPTIONS ) );
    CHECK_FALSE( is_nonmodal_instant_gameplay_action( ACTION_EXAMINE ) );
    CHECK_FALSE( is_nonmodal_instant_gameplay_action( ACTION_NULL ) );

#if defined(TILES)
    bool hot = false;
    const auto queued =
        sdltiles_shared::build_queued_named_gameplay_action( "toggle_auto_foraging", hot );
    CHECK( hot );
    CHECK_FALSE( queued.requires_ui_sync );
#endif
}

TEST_CASE( "action_set_next_option_defers_disk_save_until_flushed", "[input]" )
{
    options_manager &opts = get_options();
    options_manager::cOpt &opt = opts.get_option( "AUTO_FORAGING" );
    const std::string original = opt.getValue();
    on_out_of_scope restore( [&]() {
        opt.setValue( original );
        opts.update_options_cache();
        ( void )ccb::legacy_frontends::flush_deferred_options_save( true );
    } );

    ( void )ccb::legacy_frontends::flush_deferred_options_save( true );
    REQUIRE_FALSE( ccb::legacy_frontends::has_pending_deferred_options_save() );

    std::string prev = opt.getValue();
    for( int i = 0; i < 3; ++i ) {
        ccb::internal::combat_split::action_set_next_option( "AUTO_FORAGING" );
        CHECK( opt.getValue() != prev );
        prev = opt.getValue();
        CHECK( ccb::legacy_frontends::has_pending_deferred_options_save() );
    }
    CHECK_FALSE( ccb::legacy_frontends::flush_deferred_options_save( false ) );
    CHECK( ccb::legacy_frontends::has_pending_deferred_options_save() );
    CHECK( ccb::legacy_frontends::flush_deferred_options_save( true ) );
    CHECK_FALSE( ccb::legacy_frontends::has_pending_deferred_options_save() );
}

TEST_CASE( "cancel_activity_query_cancels_coexisting_activity_with_automove", "[input][zones]" )
{
    clear_avatar();
    avatar &u = get_avatar();
    on_out_of_scope cleanup( [&]() {
        u.cancel_activity();
        ccb::domains::character::clear_destination( u );
    } );

    const tripoint_bub_ms dest = u.pos_bub() + tripoint_rel_ms::east;
    ccb::domains::character::set_destination( u, { dest } );
    u.assign_activity( player_activity( travel_activity_actor() ) );
    REQUIRE( u.has_destination() );
    REQUIRE( u.mind().activity );

    ccb::protocol::ChoiceAnswer confirm_yes;
    confirm_yes.choice_id = "game::cancel_auto_move";
    confirm_yes.confirmed = true;
    const std::vector<ccb::protocol::ChoiceAnswer> answers = { confirm_yes };
    ccb::sim::ChoiceSession session( answers );
    ccb::sim::ScopedChoiceSession bind( g->runtime(), &session );

    CHECK( ccb::domains::game::cancel_activity_query( g->runtime(), "Confirm:" ) );
    CHECK_FALSE( u.has_destination() );
    CHECK_FALSE( u.mind().activity );
}

namespace
{
class dummy_neither_actor : public activity_actor
{
    public:
        explicit dummy_neither_actor( int *calls_in ) : calls( calls_in ) {}
        const activity_id &get_type() const override {
            static const activity_id act_move_loot( "ACT_MOVE_LOOT" );
            return act_move_loot;
        }
        void start( player_activity &, Character & ) override {}
        void do_turn( player_activity &, Character &who ) override {
            if( calls != nullptr ) {
                ++( *calls );
            }
            who.mod_moves( -150 );
        }
        void finish( player_activity &, Character & ) override {}
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<dummy_neither_actor>( *this );
        }
        void serialize( JsonOut & ) const override {}
    private:
        int *calls = nullptr;
};
} // namespace

TEST_CASE( "process_avatar_activity_stops_neither_activity_when_moves_exhausted", "[input][zones]" )
{
    clear_avatar();
    avatar &u = get_avatar();
    on_out_of_scope cleanup( [&]() {
        g->runtime().activity_choices().clear();
        u.cancel_activity();
    } );

    int calls = 0;
    u.assign_activity( player_activity( dummy_neither_actor( &calls ) ) );
    REQUIRE( u.mind().activity );
    u.set_moves( 100 );

    ccb::domains::game::process_avatar_activity( u, g->runtime(), false );
    CHECK( calls == 1 );
    CHECK( u.get_moves() == -50 );

    ccb::protocol::ChoiceAnswer replay_ans;
    replay_ans.choice_id = "dummy";
    g->runtime().activity_choices().push_answer( replay_ans );
    ccb::domains::game::process_avatar_activity( u, g->runtime(), false );
    CHECK( calls == 2 );
}
