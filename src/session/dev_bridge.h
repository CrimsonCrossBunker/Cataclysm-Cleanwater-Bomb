#pragma once
#ifndef CATA_SRC_DEV_BRIDGE_H
#define CATA_SRC_DEV_BRIDGE_H

#include <cstdint>
#include <string>
#include <vector>

struct input_event;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace dev_bridge
{

struct config {
    std::string bind_host = "127.0.0.1";
    std::uint16_t bind_port = 0;
    std::string info_path;
    std::string token;
    bool suppress_error_popups = true;
};

/** Start the loopback-only AI dev bridge on a background IO thread. */
bool start( const config &cfg, std::string &error );

/** Stop the dev bridge server and wake/reject any pending RPC callers. */
void stop();

/** Fast lock-free check whether the dev bridge is running. */
bool is_active();

/** Fast lock-free check whether any RPC command is waiting to run on the main thread. */
bool has_pending_commands();

/** Fast check whether send_keys settle waiters are ready to resolve (all injected keys consumed). */
bool has_ready_settle_waiters();

/** Whether interactive debugmsg error popups should be suppressed while active. */
bool suppress_error_popups();

/** Record a debugmsg emitted while the dev bridge is active. */
void record_debugmsg( const char *filename, const char *line, const char *funcname,
                      const std::string &text );

/** Execute queued RPC commands on the main game thread (safe point). */
void pump_main_thread();

/** Pop the next injected synthetic input_event, if any. */
bool try_pop_injected_key( input_event &out );

/** Block on the headless platform backend until injected input arrives or timeout_ms elapses. */
input_event wait_for_headless_input( int timeout_ms );

/**
 * Notify the bridge that the main thread has arrived at an input poll boundary
 * (resolves pending send_keys waiters once all injected keys have been consumed).
 */
void on_wait_poll_boundary();

/** Track whether g->u and the live world map are fully initialized. */
void set_in_world( bool active, ccb::sim::WorldRuntime *world = nullptr );

class scoped_in_world
{
    public:
        explicit scoped_in_world( ccb::sim::WorldRuntime *world = nullptr ) {
            set_in_world( true, world );
        }
        ~scoped_in_world() {
            set_in_world( false, nullptr );
        }
        scoped_in_world( const scoped_in_world & ) = delete;
        scoped_in_world &operator=( const scoped_in_world & ) = delete;
};

/** Capture current curses screen lines as UTF-8 text (implemented by active UI backend). */
std::vector<std::string> capture_curses_screen_text();

} // namespace dev_bridge

#endif // CATA_SRC_DEV_BRIDGE_H
