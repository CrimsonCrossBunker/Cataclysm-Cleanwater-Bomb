#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/interaction/interaction_ui_bridge.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <translation.h>

#include "avatar.h"
#include "coordinates.h"
#include "game.h"
#include "input_popup.h"
#include "lua_platform_interaction.h"
#include "output.h"
#include "popup.h"
#include "ranged.h"
#include "uilist.h"

namespace cata::lua_platform
{

std::optional<tripoint_bub_ms> choose_map_square_ui(
    const tripoint_bub_ms &center, const std::string &message, const bool allow_vertical )
{
    if( !message.empty() ) {
        static_popup popup;
        popup.on_top( true );
        popup.message( "%s", message );
    }
    tripoint_bub_ms mutable_center = center;
    const look_around_params parameters = {
        true, mutable_center, center, false, true, true, allow_vertical
    };
    return g->look_around( parameters ).position;
}

std::optional<tripoint_bub_ms> choose_visible_map_square_ui(
    const std::string &message, const int range )
{
    if( !message.empty() ) {
        static_popup popup;
        popup.on_top( true );
        popup.message( "%s", message );
    }
    avatar viewpoint;
    viewpoint.set_pos_abs_only( get_avatar().pos_abs() );
    const target_handler::trajectory trajectory =
        target_handler::mode_select_only( viewpoint, range );
    if( trajectory.empty() ) {
        return std::nullopt;
    }
    return trajectory.back();
}

std::optional<std::pair<tripoint_bub_ms, tripoint_bub_ms>> choose_area_ui(
    const tripoint_bub_ms &center, const std::string &message, const bool allow_vertical )
{
    static_popup popup;
    popup.on_top( true );
    popup.message(
        "%s (%s)", message, to_translation( "Select first point." ).translated() );
    tripoint_bub_ms mutable_center = center;
    const look_around_result first = g->look_around(
                                         false, mutable_center, center, false, true, false,
                                         false, tripoint_bub_ms::zero,
                                         allow_vertical );
    if( !first.position ) {
        return std::nullopt;
    }

    popup.message(
        "%s (%s)", message, to_translation( "Select second point." ).translated() );
    const look_around_result second = g->look_around(
                                          false, mutable_center, *first.position, true, true, false,
                                          false, tripoint_bub_ms::zero,
                                          allow_vertical );
    if( !second.position ) {
        return std::nullopt;
    }

    return std::make_pair( *first.position, *second.position );
}

bool confirm_interaction_ui( const std::string &message )
{
    return query_yn( message );
}

std::pair<std::string, bool> run_text_input_popup_ui(
    const prepared_text_input_spec &spec )
{
    auto popup = std::make_unique<string_input_popup_imgui>( spec.width, spec.default_text );
    popup->set_label( spec.label );
    popup->set_description( spec.description );
    popup->set_identifier( spec.identifier );
    const std::string entered = popup->query();
    return { entered, !popup->cancelled() };
}

std::pair<int, bool> run_number_input_popup_ui(
    const std::string &description, const int default_value )
{
    number_input_popup<int> popup( 55, default_value );
    popup.set_label( to_translation( "Input a value:" ).translated() );
    popup.set_description( description );
    const int entered = popup.query();
    return { entered, !popup.cancelled() };
}

int run_interaction_menu_ui( const prepared_interaction_menu_spec &spec )
{
    uilist menu;
    menu.text = spec.title;
    menu.allow_cancel = spec.allow_cancel;
    menu.hilight_disabled = spec.highlight_disabled;
    menu.desc_enabled = spec.desc_enabled;
    for( std::size_t index = 0; index < spec.choices.size(); ++index ) {
        const prepared_interaction_choice &choice = spec.choices[index];
        menu.entries.emplace_back(
            static_cast<int>( index ), choice.enabled,
            choice.hotkey.value_or( MENU_AUTOASSIGN ),
            choice.label, choice.description );
    }
    menu.query();
    return menu.ret;
}

std::unique_ptr<string_input_popup_imgui> prepare_game_text_input_popup(
    const sol::object &title, const sol::optional<sol::table> &requested_options )
{
    const prepared_text_input_spec spec = parse_interaction_text_input_spec(
            title, requested_options );
    auto popup = std::make_unique<string_input_popup_imgui>( spec.width, spec.default_text );
    popup->set_label( spec.label );
    popup->set_description( spec.description );
    popup->set_identifier( spec.identifier );
    return popup;
}

std::vector<std::string> prepare_game_interaction_menu(
    uilist &menu, const sol::table &entries, const sol::optional<sol::table> &requested_options )
{
    prepared_interaction_menu_spec spec = parse_interaction_menu_spec(
            entries, requested_options );
    menu.text = spec.title;
    menu.allow_cancel = spec.allow_cancel;
    menu.hilight_disabled = spec.highlight_disabled;
    menu.desc_enabled = spec.desc_enabled;
    std::vector<std::string> ids;
    ids.reserve( spec.choices.size() );
    for( std::size_t index = 0; index < spec.choices.size(); ++index ) {
        prepared_interaction_choice &choice = spec.choices[index];
        menu.entries.emplace_back(
            static_cast<int>( index ), choice.enabled,
            choice.hotkey.value_or( MENU_AUTOASSIGN ),
            choice.label, choice.description );
        ids.push_back( std::move( choice.id ) );
    }
    return ids;
}

} // namespace cata::lua_platform

#endif
