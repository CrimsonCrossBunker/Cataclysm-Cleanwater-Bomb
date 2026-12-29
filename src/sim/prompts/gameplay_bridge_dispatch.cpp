#include "sim/prompts/prompt_port_registry.h"

#include <atomic>

namespace ccb::sim::prompts
{

namespace
{
std::atomic<bool> g_wait_popup_active{ false };
} // namespace

void show_gameplay_progress_popup( const std::string &wait_message )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            g_wait_popup_active.store( true, std::memory_order_release );
            detail::ui_call( [&]() {
                port->show_gameplay_progress_popup( wait_message );
            } );
        }
    }
}

void reset_gameplay_wait_popup()
{
    ccb::sim::session::clear_activity_progress();
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            if( ccb::sim::session::on_sim_thread() ) {
                if( !g_wait_popup_active.exchange( false, std::memory_order_acq_rel ) ) {
                    return;
                }
                ccb::sim::session::post_async_to_ui_thread( []() {
                    if( IGameplayBridgePort *const p = gameplay_bridge_port() ) {
                        p->reset_gameplay_wait_popup();
                    }
                } );
                return;
            }
            g_wait_popup_active.store( false, std::memory_order_release );
            port->reset_gameplay_wait_popup();
        }
    }
}

void show_gameplay_wait_overlay( const std::string &wait_message )
{
    ccb::sim::session::clear_activity_progress();
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            g_wait_popup_active.store( true, std::memory_order_release );
            detail::ui_call( [&]() {
                port->show_gameplay_wait_overlay( wait_message );
            } );
        }
    }
}

bool is_gameplay_wait_popup_active() noexcept
{
    return g_wait_popup_active.load( std::memory_order_acquire );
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
            detail::ui_call( [&]() {
                port->refresh_gameplay_pixel_minimap( clear_before_refresh );
            } );
        }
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
        return detail::ui_call( [&]() {
            return port->show_debug_error_prompt_ui(
                       formatted_report, error_message, instructions );
        } );
    }
    return false;
}

void show_blood_test_results(
    const std::vector<std::string> &effect_descriptions,
    const std::vector<ColorAttrView> &colors )
{
    if( active_scripted_prompt_driver() == nullptr ) {
        if( IGameplayBridgePort *const port = gameplay_bridge_port() ) {
            detail::ui_call( [&]() {
                port->show_blood_test_results( effect_descriptions, colors );
            } );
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
        detail::ui_call( [&]() {
            port->show_auto_pickup_rule_matches_ui( rule_str, matching_items );
        } );
    }
}

} // namespace ccb::sim::prompts
