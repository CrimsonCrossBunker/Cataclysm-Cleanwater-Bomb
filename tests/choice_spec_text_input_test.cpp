#include <string>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/systems/output_text.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/choice_spec_ui_internal.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"

namespace ui_detail = ccb::legacy_frontends::menus::choice_ui_detail;

TEST_CASE( "choice_spec_text_input_layout_splits_zone_filter_prompt", "[choice_spec][zones]" )
{
    const std::string filter_help = item_filter_rule_string( item_filter_type::FILTER );
    const std::string prompt = _( "Filter:" ) + std::string( "\n" ) + filter_help;
    const ccb::protocol::ChoiceSpec spec =
        ccb::protocol::ChoiceSpec::text_input( "clzones::query_loot", prompt, true, "old_filter" );

    const ui_detail::text_input_popup_layout wide =
        ui_detail::build_text_input_popup_layout( spec, prompt, 120 );
    CHECK( wide.width == 70 );
    CHECK( wide.title == _( "Filter:" ) );
    CHECK( wide.description == filter_help );
    CHECK( wide.description_monofont );
    CHECK( wide.description_color == c_white );
    CHECK( wide.identifier == "item_filter" );

    const ui_detail::text_input_popup_layout narrow =
        ui_detail::build_text_input_popup_layout( spec, prompt, 60 );
    CHECK( narrow.width == 56 );

    const ui_detail::text_input_popup_layout fallback =
        ui_detail::build_text_input_popup_layout( spec, prompt, 0 );
    CHECK( fallback.width == 70 );
}

TEST_CASE( "choice_spec_text_input_layout_handles_short_multiline_long_and_colored_prompts",
           "[choice_spec][zones]" )
{
    const std::string short_prompt = "Rename zone";
    const ccb::protocol::ChoiceSpec short_spec =
        ccb::protocol::ChoiceSpec::text_input( "test::rename", short_prompt, true );
    const ui_detail::text_input_popup_layout short_layout =
        ui_detail::build_text_input_popup_layout( short_spec, short_prompt, 120 );
    CHECK( short_layout.width == 55 );
    CHECK( short_layout.title == short_prompt );
    CHECK( short_layout.description.empty() );
    CHECK_FALSE( short_layout.description_monofont );
    CHECK( short_layout.identifier.empty() );

    const std::string multiline_prompt =
        "(To delete, clear the text and confirm)\nEngrave what?";
    const ccb::protocol::ChoiceSpec multi_spec =
        ccb::protocol::ChoiceSpec::text_input( "test::inscribe", multiline_prompt, true );
    const ui_detail::text_input_popup_layout multi_layout =
        ui_detail::build_text_input_popup_layout( multi_spec, multiline_prompt, 120 );
    CHECK( multi_layout.title == "(To delete, clear the text and confirm)" );
    CHECK( multi_layout.description == "Engrave what?" );
    CHECK_FALSE( multi_layout.description_monofont );
    CHECK( multi_layout.identifier.empty() );

    const std::string long_prompt( 70, 'a' );
    const ccb::protocol::ChoiceSpec long_spec =
        ccb::protocol::ChoiceSpec::text_input( "test::long", long_prompt, true );
    const ui_detail::text_input_popup_layout long_layout =
        ui_detail::build_text_input_popup_layout( long_spec, long_prompt, 120 );
    CHECK( long_layout.title.empty() );
    CHECK( long_layout.description == long_prompt );
    CHECK( long_layout.description_color == c_light_red );

    const std::string colored_prompt = "Enter <color_red>tag</color>:";
    const ccb::protocol::ChoiceSpec colored_spec =
        ccb::protocol::ChoiceSpec::text_input( "test::colored", colored_prompt, true );
    const ui_detail::text_input_popup_layout colored_layout =
        ui_detail::build_text_input_popup_layout( colored_spec, colored_prompt, 120 );
    CHECK( colored_layout.title.empty() );
    CHECK( colored_layout.description == colored_prompt );
}

TEST_CASE( "loot_options_query_uses_imgui_text_input_choice_spec", "[choice_spec][zones]" )
{
    clear_avatar();
    zone_manager &mgr = get_zone_manager();
    REQUIRE( mgr.world() != nullptr );

    ccb::sim::ScopedInteractiveChoiceHandler choice_bind(
        *mgr.world(), ccb::legacy_frontends::menus::present_choice_spec, false );
    ccb::core::scripted_ui_prompt_handler prompt_handler(
        ccb::core::ui_prompt_fallback_policy::cancel );
    ccb::core::scoped_ui_prompt_hook prompt_hook( &prompt_handler );

    loot_options opts;
    opts.set_mark_value( "initial" );

    ccb::core::ui_prompt_decision confirm_dec;
    confirm_dec.handled = true;
    confirm_dec.accepted = true;
    confirm_dec.text_value = "c:food,-rotten";
    prompt_handler.enqueue_decision( confirm_dec );

    CHECK( opts.query( mgr, get_avatar() ) );
    CHECK( opts.get_mark_value() == "c:food,-rotten" );
    REQUIRE_FALSE( prompt_handler.audit_log().empty() );
    CHECK( prompt_handler.audit_log().back().kind == ccb::core::ui_prompt_kind::text_input );
    CHECK( prompt_handler.audit_log().back().source == "string_input_popup_imgui" );

    ccb::core::ui_prompt_decision cancel_dec;
    cancel_dec.handled = true;
    cancel_dec.cancelled = true;
    prompt_handler.enqueue_decision( cancel_dec );

    CHECK_FALSE( opts.query( mgr, get_avatar() ) );
    CHECK( opts.get_mark_value() == "c:food,-rotten" );
}

TEST_CASE( "present_choice_spec_notice_routes_through_notify_popup_hook", "[choice_spec][popup]" )
{
    ccb::core::scripted_ui_prompt_handler prompt_handler(
        ccb::core::ui_prompt_fallback_policy::cancel );
    ccb::core::scoped_ui_prompt_hook prompt_hook( &prompt_handler );

    const ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::notice(
            "npctalk::receive_item", "Smokes gives you 25 Merch.",
            "Smokes gives you 25 Merch.", static_cast<int>( PF_GET_KEY ) );
    const ccb::protocol::ChoiceAnswer ans = ccb::legacy_frontends::menus::present_choice_spec( spec );
    CHECK( ans.choice_id == "npctalk::receive_item" );
    CHECK( ans.confirmed );
    CHECK_FALSE( ans.cancelled );
    REQUIRE_FALSE( prompt_handler.audit_log().empty() );
    CHECK( prompt_handler.audit_log().back().kind == ccb::core::ui_prompt_kind::popup_info );
    CHECK( prompt_handler.audit_log().back().source == "npctalk::receive_item" );
    CHECK( prompt_handler.audit_log().back().message == "Smokes gives you 25 Merch." );
}

TEST_CASE( "present_choice_spec_select_many_supports_toggle_all_shortcut",
           "[choice_spec][select_many]" )
{
    std::vector<ccb::protocol::ChoiceOption> options = {
        { "0", "USB drive A", true },
        { "1", "Locked drive", false },
        { "2", "Smartphone B", true }
    };
    const ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::select_many(
            "iuse::manage_efiles_browse_devs", "Select storage devices:", std::move( options ) );

    std::vector<int> picked;
    CHECK_FALSE( ui_detail::are_all_enabled_options_selected( spec, picked ) );
    ui_detail::toggle_all_enabled_options( spec, picked );
    CHECK( picked == std::vector<int> { 0, 2 } );
    CHECK( ui_detail::are_all_enabled_options_selected( spec, picked ) );
    ui_detail::toggle_all_enabled_options( spec, picked );
    CHECK( picked.empty() );

    struct recording_prompt_handler final : ccb::core::ui_prompt_handler_iface {
        std::vector<int> retvals = { 3, 3, 3, 4 };
        std::size_t step = 0;
        std::vector<std::string> toggle_labels;

        ccb::core::ui_prompt_decision handle_prompt(
            const ccb::core::ui_prompt_call &call ) override {
            if( call.options.size() > 3 ) {
                toggle_labels.push_back( call.options[3].label );
            }
            ccb::core::ui_prompt_decision dec;
            dec.handled = true;
            if( step < retvals.size() ) {
                dec.accepted = true;
                dec.selected_retval = retvals[step++];
            } else {
                dec.cancelled = true;
            }
            return dec;
        }
    };

    recording_prompt_handler prompt_handler;
    ccb::core::scoped_ui_prompt_hook prompt_hook( &prompt_handler );

    const ccb::protocol::ChoiceAnswer ans = ccb::legacy_frontends::menus::present_choice_spec( spec );
    CHECK( ans.confirmed );
    CHECK_FALSE( ans.cancelled );
    CHECK( ans.selected_indices == std::vector<int> { 0, 2 } );
    REQUIRE( prompt_handler.toggle_labels.size() == 4 );
    CHECK( prompt_handler.toggle_labels[0] == _( "Select all" ) );
    CHECK( prompt_handler.toggle_labels[1] == _( "Deselect all" ) );
    CHECK( prompt_handler.toggle_labels[2] == _( "Select all" ) );
    CHECK( prompt_handler.toggle_labels[3] == _( "Deselect all" ) );
}
