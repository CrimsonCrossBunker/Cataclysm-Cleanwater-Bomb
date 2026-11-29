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
    computer_terminal_window &win, std::function<void()> on_redraw )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            handle_ = port->make_computer_terminal_ui( win, std::move( on_redraw ) );
        }
    }
}

ScopedComputerTerminalUi::~ScopedComputerTerminalUi() = default;

void show_gameplay_progress_popup( game &g_inst, const std::string &wait_message )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->show_gameplay_progress_popup( g_inst, wait_message );
        }
    }
}

void reset_gameplay_wait_popup( game &g_inst )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->reset_gameplay_wait_popup( g_inst );
        }
    }
}

void show_gameplay_wait_overlay( game &g_inst, const std::string &wait_message )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->show_gameplay_wait_overlay( g_inst, wait_message );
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
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->show_auto_pickup_rule_matches_ui( rule_str, matching_items );
        }
    }
}

game_frontend_windows *create_game_frontend_windows()
{
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        return port->create_game_frontend_windows();
    }
    return nullptr;
}

void destroy_game_frontend_windows( game_frontend_windows *const win )
{
    if( win == nullptr ) {
        return;
    }
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        port->destroy_game_frontend_windows( win );
    }
}

void draw_scent_map_on_terrain(
    game &g_inst, const scent_map &scent, const int div,
    const ccb::protocol::world_coord &center )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_scent_map_on_terrain( g_inst, scent, div, center );
        }
    }
}

void draw_terrain_printz(
    game &g_inst, const ScreenPos2D &p, const ColorAttrView &fg,
    const std::string &text )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_printz( g_inst, p, fg, text );
        }
    }
}

void draw_terrain_putch(
    game &g_inst, const ScreenPos2D &p, const ColorAttrView &fg, const int ch )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_putch( g_inst, p, fg, ch );
        }
    }
}

void draw_terrain_putch(
    game &g_inst, const ScreenPos2D &p, const ColorAttrView &fg,
    const std::string &ch )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_putch( g_inst, p, fg, ch );
        }
    }
}

void draw_terrain_creature_2d(
    game &g_inst, const Creature &critter, const ScreenPos2D &origin,
    const bool inverted )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_creature_2d( g_inst, critter, origin, inverted );
        }
    }
}

void draw_terrain_creature_3d(
    game &g_inst, const Creature &critter, const ccb::protocol::world_coord &origin,
    const bool inverted )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_creature_3d( g_inst, critter, origin, inverted );
        }
    }
}

void draw_terrain_highlight_tile(
    game &g_inst, const map &here, const ccb::protocol::world_coord &p,
    const std::optional<ccb::protocol::world_coord> &center )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            port->draw_terrain_highlight_tile( g_inst, here, p, center );
        }
    }
}

std::optional<ccb::protocol::world_coord> get_terrain_mouse_coordinates(
    const game &g_inst, const input_context &ctxt, const ScreenPos2D &offset,
    const bool center_cursor )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
        return port->get_terrain_mouse_coordinates( g_inst, ctxt, offset, center_cursor );
    }
    return std::nullopt;
}

} // namespace ccb::sim::prompts
