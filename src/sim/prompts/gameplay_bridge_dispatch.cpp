#include "sim/prompts/prompt_port_registry.h"

#include <utility>

namespace ccb::sim::prompts
{

ScopedMainUiBridge::ScopedMainUiBridge()
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            handle_ = port->make_main_ui_bridge();
        }
    }
}

ScopedMainUiBridge::~ScopedMainUiBridge() = default;

ScopedComputerTerminalUi::ScopedComputerTerminalUi(
    const ComputerTerminalSessionId session_id, std::function<void()> on_redraw )
{
    if( session_id != 0 && active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            handle_ = port->make_computer_terminal_ui( session_id, std::move( on_redraw ) );
        }
    }
}

ScopedComputerTerminalUi::~ScopedComputerTerminalUi() = default;

void show_gameplay_progress_popup( const std::string &wait_message )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->show_gameplay_progress_popup( wait_message );
        }
    }
}

void reset_gameplay_wait_popup()
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->reset_gameplay_wait_popup();
        }
    }
}

void show_gameplay_wait_overlay( const std::string &wait_message )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->show_gameplay_wait_overlay( wait_message );
        }
    }
}

bool is_imgui_clear_pending()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        return port->is_imgui_clear_pending();
    }
    return false;
}

ScreenDims2D gameplay_terrain_window_dims()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        return port->gameplay_terrain_window_dims();
    }
    return ScreenDims2D{ 80, 24 };
}

bool has_gameplay_pixel_minimap()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        return port->has_gameplay_pixel_minimap();
    }
    return false;
}

void refresh_gameplay_pixel_minimap( const bool clear_before_refresh )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->refresh_gameplay_pixel_minimap( clear_before_refresh );
        }
    }
}

void init_curses_interface_bridge()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->init_curses_interface_bridge();
    }
}

void shutdown_curses_interface_bridge()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->shutdown_curses_interface_bridge();
    }
}

void set_curses_cursor_visibility_bridge( const int visibility )
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->set_curses_cursor_visibility_bridge( visibility );
    }
}

void refresh_frontend_invalidated_bridge()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->refresh_frontend_invalidated_bridge();
    }
}

void initialize_imgui_frontend_bridge()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->initialize_imgui_frontend_bridge();
    }
}

bool has_curses_screen_bridge()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        return port->has_curses_screen_bridge();
    }
    return false;
}

bool supports_256_colors_bridge()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        return port->supports_256_colors_bridge();
    }
    return false;
}

void init_curses_color_pairs_bridge()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->init_curses_color_pairs_bridge();
    }
}

void set_imgui_alloced_pair_count_bridge( const int count )
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->set_imgui_alloced_pair_count_bridge( count );
    }
}

void reset_imgui_client_bridge()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->reset_imgui_client_bridge();
    }
}

void prime_imgui_frame_bridge()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->prime_imgui_frame_bridge();
    }
}

bool show_debug_error_prompt_ui(
    const std::string &formatted_report,
    const std::string &error_message,
    const std::string &instructions )
{
    if( detail::try_scripted_notify( "debug::error_prompt", error_message ) ) {
        return false;
    }
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        return port->show_debug_error_prompt_ui(
                   formatted_report, error_message, instructions );
    }
    return false;
}

int autodrive_overlay_color_code( const AutodriveOverlayColor c )
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        return port->autodrive_overlay_color_code( c );
    }
    return 0;
}

void show_blood_test_results(
    const std::vector<std::string> &effect_descriptions,
    const std::vector<ColorAttrView> &colors )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->show_blood_test_results( effect_descriptions, colors );
        }
    }
}

void show_auto_pickup_rule_matches_ui(
    const std::string &rule_str,
    const std::vector<std::string> &matching_items )
{
    if( detail::try_scripted_notify( "auto_pickup::test_pattern", rule_str ) ) {
        return;
    }
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->show_auto_pickup_rule_matches_ui( rule_str, matching_items );
    }
}

void draw_scent_map_on_terrain(
    const scent_map &scent, const int div,
    const ccb::protocol::world_coord &center )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_scent_map_on_terrain( scent, div, center );
        }
    }
}

void draw_terrain_printz(
    const ScreenPos2D &p, const ColorAttrView &fg,
    const std::string &text )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_printz( p, fg, text );
        }
    }
}

void draw_terrain_putch(
    const ScreenPos2D &p, const ColorAttrView &fg, const int ch )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_putch( p, fg, ch );
        }
    }
}

void draw_terrain_putch(
    const ScreenPos2D &p, const ColorAttrView &fg,
    const std::string &ch )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_putch( p, fg, ch );
        }
    }
}

void draw_terrain_creature_2d(
    const Creature &critter, const ScreenPos2D &origin,
    const bool inverted )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_creature_2d( critter, origin, inverted );
        }
    }
}

void draw_terrain_creature_3d(
    const Creature &critter, const ccb::protocol::world_coord &origin,
    const bool inverted )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_creature_3d( critter, origin, inverted );
        }
    }
}

void draw_terrain_highlight_tile(
    const map &here, const ccb::protocol::world_coord &p,
    const std::optional<ccb::protocol::world_coord> &center )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_highlight_tile( here, p, center );
        }
    }
}

} // namespace ccb::sim::prompts
