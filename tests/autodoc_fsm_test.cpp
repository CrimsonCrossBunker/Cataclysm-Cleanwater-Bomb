#include "cata_catch.h"

#include <optional>
#include <string>

#include "domains/iexamine/autodoc_fsm.h"

using ccb::domains::iexamine::autodoc_action;
using ccb::domains::iexamine::autodoc_context;
using ccb::domains::iexamine::autodoc_phase;
using ccb::domains::iexamine::autodoc_state;
using ccb::domains::iexamine::autodoc_step_kind;
using ccb::domains::iexamine::autodoc_step_result;
using ccb::domains::iexamine::step_autodoc;

TEST_CASE( "autodoc_fsm_handles_preconditions_and_cyborg_flows",
           "[autodoc_fsm][iexamine][refactor_safety]" )
{
    SECTION( "no adjacent couch" ) {
        autodoc_state state;
        autodoc_context ctx;
        ctx.adjacent_couch = false;
        const autodoc_step_result res = step_autodoc( state, ctx );
        CHECK( state.phase == autodoc_phase::done );
        CHECK( res.kind == autodoc_step_kind::notify_and_exit );
        CHECK( res.source_id == "iexamine::autodoc_no_couch" );
    }

    SECTION( "dead corpse on couch" ) {
        autodoc_state state;
        autodoc_context ctx;
        ctx.adjacent_couch = true;
        ctx.has_cyborg = true;
        ctx.cyborg_is_dead_corpse = true;
        const autodoc_step_result res = step_autodoc( state, ctx );
        CHECK( state.phase == autodoc_phase::done );
        CHECK( res.kind == autodoc_step_kind::notify_and_exit );
        CHECK( res.source_id == "iexamine::autodoc_corpse" );
    }

    SECTION( "full cyborg on couch" ) {
        autodoc_state state;
        autodoc_context ctx;
        ctx.adjacent_couch = true;
        ctx.has_cyborg = true;
        ctx.cyborg_is_full_cyborg = true;
        const autodoc_step_result res = step_autodoc( state, ctx );
        CHECK( state.phase == autodoc_phase::done );
        CHECK( res.kind == autodoc_step_kind::notify_and_exit );
        CHECK( res.source_id == "iexamine::autodoc_full_cyborg" );
    }

    SECTION( "cyborg uninstall saves cyborg on personality override" ) {
        autodoc_state state;
        autodoc_context ctx;
        ctx.adjacent_couch = true;
        ctx.has_cyborg = true;
        const autodoc_step_result s0 = step_autodoc( state, ctx );
        REQUIRE( state.phase == autodoc_phase::cyborg_menu );
        REQUIRE( s0.kind == autodoc_step_kind::choose_menu );
        REQUIRE( s0.source_id == "iexamine::autodoc_cyborg" );

        const autodoc_step_result s1 = step_autodoc( state, ctx, 2 );
        REQUIRE( state.phase == autodoc_phase::cyborg_uninstall_menu );
        REQUIRE( s1.kind == autodoc_step_kind::choose_label );
        REQUIRE( s1.source_id == "iexamine::autodoc_cyborg_uninstall" );
        REQUIRE( s1.options.size() == 7 );

        const autodoc_step_result s2 = step_autodoc( state, ctx, 0 );
        CHECK( state.phase == autodoc_phase::done );
        CHECK( s2.kind == autodoc_step_kind::execute_action );
        CHECK( s2.action == autodoc_action::save_cyborg );
    }

    SECTION( "cyborg uninstall crashes on corrupted selection" ) {
        autodoc_state state;
        autodoc_context ctx;
        ctx.adjacent_couch = true;
        ctx.has_cyborg = true;
        REQUIRE( step_autodoc( state, ctx ).kind == autodoc_step_kind::choose_menu );
        REQUIRE( step_autodoc( state, ctx, 2 ).kind == autodoc_step_kind::choose_label );
        const autodoc_step_result s2 = step_autodoc( state, ctx, 3 );
        CHECK( state.phase == autodoc_phase::done );
        CHECK( s2.kind == autodoc_step_kind::notify_and_exit );
        CHECK( s2.source_id == "iexamine::autodoc_cyborg_unknown" );
    }

    SECTION( "cyborg install reports no space" ) {
        autodoc_state state;
        autodoc_context ctx;
        ctx.adjacent_couch = true;
        ctx.has_cyborg = true;
        REQUIRE( step_autodoc( state, ctx ).kind == autodoc_step_kind::choose_menu );
        const autodoc_step_result s1 = step_autodoc( state, ctx, 1 );
        CHECK( state.phase == autodoc_phase::done );
        CHECK( s1.kind == autodoc_step_kind::notify_and_exit );
        CHECK( s1.source_id == "iexamine::autodoc_cyborg_no_space" );
    }

    SECTION( "no patient and busy patient" ) {
        autodoc_state s_empty;
        autodoc_context ctx_empty;
        ctx_empty.adjacent_couch = true;
        const autodoc_step_result r_empty = step_autodoc( s_empty, ctx_empty );
        CHECK( r_empty.kind == autodoc_step_kind::notify_and_exit );
        CHECK( r_empty.source_id == "iexamine::autodoc_no_patient" );

        autodoc_state s_busy;
        autodoc_context ctx_busy;
        ctx_busy.adjacent_couch = true;
        ctx_busy.has_patient = true;
        ctx_busy.patient_busy = true;
        ctx_busy.busy_remaining = "5 minutes";
        const autodoc_step_result r_busy = step_autodoc( s_busy, ctx_busy );
        CHECK( r_busy.kind == autodoc_step_kind::notify_and_exit );
        CHECK( r_busy.source_id == "iexamine::autodoc_busy" );
        CHECK( r_busy.log_busy );
    }
}

TEST_CASE( "autodoc_fsm_handles_patient_operations",
           "[autodoc_fsm][iexamine][refactor_safety]" )
{
    autodoc_context base;
    base.adjacent_couch = true;
    base.has_patient = true;
    base.unsafe_usage = true;
    base.arm_splint_count = 1;
    base.leg_splint_count = 2;
    base.patient_bionics = { { "bio_ears", "Audio" }, { "bio_power_storage", "Power" } };

    SECTION( "main menu transitions to uninstall picker and selects index" ) {
        autodoc_state state;
        const autodoc_step_result menu = step_autodoc( state, base );
        REQUIRE( state.phase == autodoc_phase::patient_menu );
        REQUIRE( menu.kind == autodoc_step_kind::choose_menu );
        REQUIRE( menu.options.size() == 6 );
        CHECK( menu.text.find( "WARNING" ) != std::string::npos );

        const autodoc_step_result picker = step_autodoc( state, base, 1 );
        REQUIRE( state.phase == autodoc_phase::patient_uninstall_menu );
        REQUIRE( picker.kind == autodoc_step_kind::choose_label );
        REQUIRE( picker.source_id == "iexamine::autodoc_uninstall" );
        REQUIRE( picker.options.size() == 2 );

        const autodoc_step_result exec = step_autodoc( state, base, 1 );
        CHECK( state.phase == autodoc_phase::done );
        CHECK( exec.kind == autodoc_step_kind::execute_action );
        CHECK( exec.action == autodoc_action::uninstall_cbm );
        CHECK( exec.selected_index == 1 );
    }

    SECTION( "uninstall with empty bionics exits with notice" ) {
        autodoc_state state;
        autodoc_context ctx = base;
        ctx.patient_bionics.clear();
        REQUIRE( step_autodoc( state, ctx ).kind == autodoc_step_kind::choose_menu );
        const autodoc_step_result res = step_autodoc( state, ctx, 1 );
        CHECK( state.phase == autodoc_phase::done );
        CHECK( res.kind == autodoc_step_kind::notify_and_exit );
        CHECK( res.source_id == "iexamine::autodoc_notice" );
    }

    SECTION( "bonesetting without splints exits with notice" ) {
        autodoc_state state;
        autodoc_context ctx = base;
        ctx.arm_splint_count = 0;
        ctx.leg_splint_count = 0;
        REQUIRE( step_autodoc( state, ctx ).kind == autodoc_step_kind::choose_menu );
        const autodoc_step_result res = step_autodoc( state, ctx, 2 );
        CHECK( state.phase == autodoc_phase::done );
        CHECK( res.kind == autodoc_step_kind::notify_and_exit );
        CHECK( res.source_id == "iexamine::autodoc_no_splints" );
    }

    SECTION( "direct actions and cancellation" ) {
        for( const auto &[choice, expected] : std::vector<std::pair<int, autodoc_action>> {
        { 0, autodoc_action::install_cbm },
        { 2, autodoc_action::bonesetting },
        { 3, autodoc_action::treat_wounds },
        { 4, autodoc_action::rad_away },
        { 5, autodoc_action::blood_analysis },
    } ) {
            autodoc_state state;
            REQUIRE( step_autodoc( state, base ).kind == autodoc_step_kind::choose_menu );
            const autodoc_step_result res = step_autodoc( state, base, choice );
            CHECK( state.phase == autodoc_phase::done );
            CHECK( res.kind == autodoc_step_kind::execute_action );
            CHECK( res.action == expected );
        }

        autodoc_state cancel_state;
        REQUIRE( step_autodoc( cancel_state, base ).kind == autodoc_step_kind::choose_menu );
        const autodoc_step_result cancelled = step_autodoc( cancel_state, base, -1 );
        CHECK( cancel_state.phase == autodoc_phase::done );
        CHECK( cancelled.kind == autodoc_step_kind::cancel );
    }
}
