#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_GAMEPLAY_BRIDGE_PORT_H
#define CATA_SRC_SIM_PROMPTS_GAMEPLAY_BRIDGE_PORT_H

#include <string>
#include <vector>

#include "sim/prompts/prompt_types.h"

namespace ccb::sim::prompts
{

class IGameplayBridgePort
{
    public:
        virtual ~IGameplayBridgePort() = default;

        virtual void show_gameplay_progress_popup( const std::string &wait_message ) = 0;
        virtual void reset_gameplay_wait_popup() = 0;
        virtual void show_gameplay_wait_overlay( const std::string &wait_message ) = 0;
        virtual ScreenDims2D gameplay_terrain_window_dims() = 0;
        virtual bool has_gameplay_pixel_minimap() = 0;
        virtual void refresh_gameplay_pixel_minimap( bool clear_before_refresh ) = 0;

        virtual bool show_debug_error_prompt_ui(
            const std::string &formatted_report,
            const std::string &error_message,
            const std::string &instructions ) = 0;
        virtual void show_blood_test_results(
            const std::vector<std::string> &effect_descriptions,
            const std::vector<ColorAttrView> &colors ) = 0;
        virtual void show_auto_pickup_rule_matches_ui(
            const std::string &rule_str,
            const std::vector<std::string> &matching_items ) = 0;
};

void show_gameplay_progress_popup( const std::string &wait_message );
void reset_gameplay_wait_popup();
void show_gameplay_wait_overlay( const std::string &wait_message );
bool is_gameplay_wait_popup_active() noexcept;
ScreenDims2D gameplay_terrain_window_dims();
bool has_gameplay_pixel_minimap();
void refresh_gameplay_pixel_minimap( bool clear_before_refresh );

bool show_debug_error_prompt_ui(
    const std::string &formatted_report,
    const std::string &error_message,
    const std::string &instructions );
void show_blood_test_results(
    const std::vector<std::string> &effect_descriptions,
    const std::vector<ColorAttrView> &colors );
void show_auto_pickup_rule_matches_ui(
    const std::string &rule_str,
    const std::vector<std::string> &matching_items );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_GAMEPLAY_BRIDGE_PORT_H
