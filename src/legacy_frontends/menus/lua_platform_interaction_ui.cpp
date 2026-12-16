#if CATA_ENABLE_LUA_PLATFORM

#include "legacy_frontends/menus/interaction_ui_bridge.h"
#include "scripting/lua_platform/interaction/interaction_internal.h"

#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/translation.h"

#include "avatar.h"
#include "domains/systems/coordinates.h"
#include "domains/character/player_session_state.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "game.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "legacy_frontends/menus/game_inventory_ui.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_interaction.h"
#include "legacy_frontends/menus/lua_platform_interaction_ui.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/worldgen/overmap_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/map/map_scale_constants.h"
#include "domains/combat/ranged.h"
#include "legacy_frontends/menus/uilist.h"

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
    avatar &viewpoint = get_avatar();
    const int effective_range = range > 0 ? range : MAX_VIEW_DISTANCE;
    const target_handler::trajectory trajectory =
        target_handler::mode_select_only( viewpoint, effective_range );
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

bool is_interaction_prompt_headless()
{
    return ccb::core::has_active_ui_prompt_hook();
}

std::optional<tripoint_abs_omt> choose_overmap_point_ui(
    const std::string &message, const tripoint_abs_omt &center,
    const std::optional<int> &distance )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return std::nullopt;
    }
    if( distance ) {
        ui::omap::range_mark( center, *distance );
    }
    const tripoint_abs_omt selected =
        ui::omap::choose_point(
            message, center, false,
            distance.value_or( std::numeric_limits<int>::max() ) );
    if( distance ) {
        ui::omap::range_mark( center, *distance, false );
    }
    if( selected == tripoint_abs_omt::invalid ) {
        return std::nullopt;
    }
    return selected;
}

bool confirm_interaction_ui( const std::string &message )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "lua_platform_interaction::confirm", message ) ) {
        return *ans;
    }
    return query_yn( message );
}

std::optional<std::string> prompt_interaction_text_headless_ui(
    const std::string &title, const std::string &default_text )
{
    return ccb::core::try_headless_text_input(
               "lua_platform_interaction::input_text", title, default_text );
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

std::optional<int> prompt_interaction_number_headless_ui(
    const std::string &description, const int default_value )
{
    if( const std::optional<double> val = ccb::core::try_headless_number_input(
            "lua_platform_interaction::input_number",
            description, static_cast<double>( default_value ) ) ) {
        if( std::isfinite( *val ) &&
            *val >= static_cast<double>( std::numeric_limits<int>::min() ) &&
            *val <= static_cast<double>( std::numeric_limits<int>::max() ) ) {
            return static_cast<int>( *val );
        }
    }
    return std::nullopt;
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

std::optional<int> prompt_interaction_choose_headless_ui(
    const std::string &title, const std::vector<prepared_interaction_choice> &choices,
    const bool allow_cancel )
{
    std::vector<ccb::core::ui_prompt_option> prompt_options;
    prompt_options.reserve( choices.size() );
    for( std::size_t index = 0; index < choices.size(); ++index ) {
        prompt_options.push_back( {
            static_cast<int>( index ),
            choices[index].id,
            choices[index].label,
            choices[index].enabled
        } );
    }
    return ccb::core::try_headless_choose(
               "lua_platform_interaction::choose", title, prompt_options, allow_cancel );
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

int choose_simple_menu_ui(
    const std::string &title, const std::vector<std::string> &labels, const bool allow_cancel )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( labels.size() );
        for( std::size_t index = 0; index < labels.size(); ++index ) {
            options.push_back( {
                static_cast<int>( index ),
                std::to_string( index ),
                labels[index],
                true
            } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "lua_platform::simple_menu", title, options, allow_cancel ) ) {
            return *chosen;
        }
        return -1;
    }
    uilist menu;
    menu.allow_cancel = allow_cancel;
    menu.title = title;
    for( const std::string &lbl : labels ) {
        menu.addentry( MENU_AUTOASSIGN, true, MENU_AUTOASSIGN, lbl );
    }
    menu.query();
    return menu.ret;
}

void notify_interaction_popup_ui( const char *source, const std::string &message )
{
    if( ccb::core::try_headless_notify_popup( source, message ) ) {
        return;
    }
    popup( "%s", message );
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

item_location choose_inventory_item_ui(
    Character &who, const std::string &title,
    const std::function<bool( const item_location & )> &filter )
{
    return game_menus::inv::titled_filter_menu( filter, who, title );
}

drop_locations choose_inventory_items_ui(
    Character &who, const std::string &title,
    const std::function<bool( const item_location & )> &filter )
{
    return game_menus::inv::titled_multi_filter_menu( filter, who, title );
}

drop_locations choose_map_inventory_items_ui(
    Character &who, const std::string &title,
    const std::vector<tripoint_bub_ms> &positions, const bool accessible, const bool multiple,
    const std::function<bool( const item_location & )> &filter )
{
    inventory_filter_preset preset( filter );
    if( !multiple ) {
        inventory_pick_selector selector( who, preset );
        selector.set_title( title );
        selector.set_display_stats( false );
        selector.clear_items();
        for( const tripoint_bub_ms &position : positions ) {
            if( accessible ) {
                selector.add_map_items( position );
            } else {
                selector.add_inaccessible_map_items( position );
            }
        }
        const item_location selected = selector.empty() ?
                                       item_location() : selector.execute();
        if( !selected ) {
            return {};
        }
        return { { selected, 1 } };
    }
    inventory_multiselector selector( who, preset );
    selector.set_title( title );
    selector.set_display_stats( false );
    selector.clear_items();
    for( const tripoint_bub_ms &position : positions ) {
        if( accessible ) {
            selector.add_map_items( position );
        } else {
            selector.add_inaccessible_map_items( position );
        }
    }
    return selector.empty() ? drop_locations() : selector.execute();
}

} // namespace cata::lua_platform

#endif
