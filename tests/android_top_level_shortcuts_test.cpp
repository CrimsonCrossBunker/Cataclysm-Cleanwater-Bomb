#if defined(TILES)

#include <vector>

#include "cata_catch.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/sdltiles_android_async.h"

TEST_CASE( "android_top_level_soft_keyboard_shortcut_policy",
           "[android_smooth][android_shortcuts]" )
{
    using sdltiles_shared::android_top_level_key_shortcut_decision;
    using sdltiles_shared::resolve_android_top_level_key_shortcut;

    input_event smash( 's', input_event_t::keyboard_char );
    smash.text = "s";
    const android_top_level_key_shortcut_decision d_smash =
        resolve_android_top_level_key_shortcut(
            CATA_TEXTINPUT, smash, false, true, true, true );
    CHECK( d_smash.stop_text_input );
    CHECK( d_smash.add_shortcut );
    CHECK( d_smash.shortcut_event == input_event( 's', input_event_t::keyboard_char ) );
    CHECK( d_smash.shortcut_event.text.empty() );

    input_event cjk( 0x4E2D, input_event_t::keyboard_char );
    cjk.text = "中";
    const android_top_level_key_shortcut_decision d_cjk =
        resolve_android_top_level_key_shortcut(
            CATA_TEXTINPUT, cjk, false, true, true, false );
    CHECK( d_cjk.stop_text_input );
    CHECK( d_cjk.add_shortcut );
    CHECK( d_cjk.shortcut_event.text == "中" );

    const input_event f8( KEY_F( 8 ), input_event_t::keyboard_char );
    const android_top_level_key_shortcut_decision d_f8 =
        resolve_android_top_level_key_shortcut(
            CATA_KEYDOWN, f8, false, true, true, true );
    CHECK( d_f8.stop_text_input );
    CHECK( d_f8.add_shortcut );
    CHECK( d_f8.shortcut_event == f8 );
    CHECK( d_f8.shortcut_event.text.empty() );

    const android_top_level_key_shortcut_decision d_unnamed =
        resolve_android_top_level_key_shortcut(
            CATA_KEYDOWN, f8, false, true, true, false );
    CHECK( d_unnamed.stop_text_input );
    CHECK_FALSE( d_unnamed.add_shortcut );

    const android_top_level_key_shortcut_decision d_keyup =
        resolve_android_top_level_key_shortcut(
            CATA_KEYUP, smash, false, true, true, true );
    CHECK_FALSE( d_keyup.stop_text_input );
    CHECK_FALSE( d_keyup.add_shortcut );

    const android_top_level_key_shortcut_decision d_hw =
        resolve_android_top_level_key_shortcut(
            CATA_TEXTINPUT, smash, true, true, true, true );
    CHECK_FALSE( d_hw.stop_text_input );
    CHECK_FALSE( d_hw.add_shortcut );

    const android_top_level_key_shortcut_decision d_no_legacy =
        resolve_android_top_level_key_shortcut(
            CATA_TEXTINPUT, smash, false, true, false, true );
    CHECK( d_no_legacy.stop_text_input );
    CHECK_FALSE( d_no_legacy.add_shortcut );

    const android_top_level_key_shortcut_decision d_no_autokb =
        resolve_android_top_level_key_shortcut(
            CATA_TEXTINPUT, smash, false, false, true, true );
    CHECK_FALSE( d_no_autokb.stop_text_input );
    CHECK( d_no_autokb.add_shortcut );
}

TEST_CASE( "android_top_level_shortcut_store_add_dedupe_and_remove",
           "[android_smooth][android_shortcuts]" )
{
    using sdltiles_shared::android_shortcut_mutation;
    using sdltiles_shared::android_shortcut_snapshot;
    using sdltiles_shared::android_top_level_state_store;

    const input_event ev0( '0', input_event_t::keyboard_char );
    const input_event evm( 'm', input_event_t::keyboard_char );
    const input_event evi( 'i', input_event_t::keyboard_char );
    const input_event evs( 's', input_event_t::keyboard_char );

    android_top_level_state_store store;
    store.publish_shortcuts( "DEFAULTMODE", { ev0, evm, evi }, 10 );

    store.queue_shortcut_mutation( {
        android_shortcut_mutation::kind::add_to_front, "DEFAULTMODE", evs, 10
    } );
    CHECK( store.snapshot_shortcuts().shortcuts ==
           std::vector<input_event> { evs, ev0, evm, evi } );

    store.queue_shortcut_mutation( {
        android_shortcut_mutation::kind::add_to_front, "DEFAULTMODE", evm, 11
    } );
    CHECK( store.snapshot_shortcuts().shortcuts ==
           std::vector<input_event> { evm, evs, ev0, evi } );

    store.queue_shortcut_mutation( {
        android_shortcut_mutation::kind::remove_event, "DEFAULTMODE", ev0, 12
    } );
    CHECK( store.snapshot_shortcuts().shortcuts ==
           std::vector<input_event> { evm, evs, evi } );

    store.queue_shortcut_mutation( {
        android_shortcut_mutation::kind::add_to_front, "DEFAULTMODE____SHORTCUTS", ev0, 13
    } );
    const android_shortcut_snapshot snap = store.snapshot_shortcuts();
    CHECK( snap.shortcuts == std::vector<input_event> { evm, evs, evi } );

    const std::vector<android_shortcut_mutation> pending = store.take_shortcut_mutations();
    REQUIRE( pending.size() == 4 );
    CHECK( pending[0].op == android_shortcut_mutation::kind::add_to_front );
    CHECK( pending[0].event == evs );
    CHECK( pending[1].event == evm );
    CHECK( pending[2].op == android_shortcut_mutation::kind::remove_event );
    CHECK( pending[2].event == ev0 );
    CHECK( pending[3].list_key == "DEFAULTMODE____SHORTCUTS" );
    CHECK( store.take_shortcut_mutations().empty() );
}

TEST_CASE( "android_top_level_sdl_textinput_translates_into_shortcut_decision",
           "[android_smooth][android_shortcuts]" )
{
    SDL_Event ev{};
    ev.type = CATA_TEXTINPUT;
    ev.text.text = "s";

    input_event key_evt;
    REQUIRE( translate_top_level_sdl_key_event( ev, keyboard_mode::keychar, true, key_evt ) );
    CHECK( key_evt == input_event( 's', input_event_t::keyboard_char ) );
    CHECK( key_evt.text == "s" );

    const sdltiles_shared::android_top_level_key_shortcut_decision decision =
        sdltiles_shared::resolve_android_top_level_key_shortcut(
            ev.type, key_evt, false, true, true, true );
    CHECK( decision.stop_text_input );
    CHECK( decision.add_shortcut );
    CHECK( decision.shortcut_event == input_event( 's', input_event_t::keyboard_char ) );
    CHECK( decision.shortcut_event.text.empty() );
}

#endif // TILES
