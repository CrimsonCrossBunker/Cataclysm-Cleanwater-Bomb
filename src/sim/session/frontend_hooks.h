#pragma once
#ifndef CATA_SRC_SIM_SESSION_FRONTEND_HOOKS_H
#define CATA_SRC_SIM_SESSION_FRONTEND_HOOKS_H

namespace ccb::sim::session
{

/**
 * Downward L3 -> L1 lifecycle notification: interactive frontends inform
 * debugmsg buffering when a live curses/SDL screen is ready to present
 * interactive error prompts (and false on teardown). Headless defaults to false.
 */
void set_debug_ui_screen_ready( bool ready ) noexcept;

/**
 * Downward L3 -> L1 color palette configuration: interactive frontends report
 * 256-color terminal support and trigger pure-SIM logical color table init.
 */
void set_sim_color_256_support( bool supported ) noexcept;
void init_sim_color_tables();

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_SESSION_FRONTEND_HOOKS_H
