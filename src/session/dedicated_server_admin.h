#pragma once
#ifndef CATA_SRC_SESSION_DEDICATED_SERVER_ADMIN_H
#define CATA_SRC_SESSION_DEDICATED_SERVER_ADMIN_H

#include <chrono>
#include <csignal>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::session
{

struct DedicatedServerOptions;

class ServerMaintenanceController
{
    public:
        ServerMaintenanceController(
            sim::WorldRuntime &rt_in,
            const DedicatedServerOptions &opts_in,
            volatile std::sig_atomic_t &shutdown_flag ) noexcept;

        bool should_exit() const noexcept;
        void request_shutdown() noexcept;
        void on_wait_tick();
        void on_main_loop_turn();

    private:
        void run_maintenance( bool from_wait_loop );
        void poll_stdin();
        void consume_stdin_chunk( std::string_view chunk );
        void handle_admin_line( std::string_view raw_line );
        void handle_kick_command( std::string_view target );
        void print_status() const;
        void print_players() const;

        sim::WorldRuntime &rt_;
        const DedicatedServerOptions &opts_;
        volatile std::sig_atomic_t &shutdown_flag_;
        std::chrono::steady_clock::time_point last_autosave_;
        std::chrono::steady_clock::time_point last_tick_at_;
        std::optional<std::chrono::steady_clock::time_point> empty_since_;
        std::uint64_t uptime_ticks_ = 0;
        std::string stdin_buffer_;
        bool stdin_eof_ = false;
        bool exit_requested_ = false;
};

} // namespace ccb::session

#endif // CATA_SRC_SESSION_DEDICATED_SERVER_ADMIN_H
