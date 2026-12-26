#pragma once
#ifndef CATA_SRC_DEV_BRIDGE_INTERNAL_H
#define CATA_SRC_DEV_BRIDGE_INTERNAL_H

#include <asio.hpp> // IWYU pragma: export

#include <atomic> // IWYU pragma: export
#include <chrono> // IWYU pragma: export
#include <condition_variable> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <deque> // IWYU pragma: export
#include <future> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <mutex> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <thread> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/map/coords_fwd.h" // IWYU pragma: export
#include "domains/systems/input_enums.h" // IWYU pragma: export
#include "protocol/world_view.h" // IWYU pragma: export
#include "sim/prompts/gameplay_prompt_port.h" // IWYU pragma: export

class JsonObject;
class JsonOut;
struct WORLD;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::dev_bridge_split
{

constexpr std::size_t max_rpc_line_bytes = 262144;
constexpr std::size_t max_error_buffer = 512;

struct buffered_debugmsg {
    std::uint64_t seq = 0;
    std::string file;
    std::string line;
    std::string func;
    std::string text;
};

struct queued_command {
    std::string method;
    std::string params_json;
    std::string rpc_id_json;
    std::promise<std::string> response_promise;
};

struct key_settle_waiter {
    std::atomic<bool> resolved{ false };
    std::string rpc_id_json;
    int keys_sent = 0;
    std::chrono::steady_clock::time_point deadline;
    std::promise<std::string> response_promise;
};

struct bridge_state {
    std::atomic<bool> active{ false };
    std::atomic<bool> suppress_popups{ true };
    std::atomic<bool> in_world{ false };
    std::atomic<ccb::sim::WorldRuntime *> world_{ nullptr };
    std::atomic<bool> stop_requested{ false };

    std::string bind_host;
    std::uint16_t bound_port = 0;
    std::string info_path;
    std::string auth_token;

    std::shared_ptr<asio::io_context> io_ctx;
    std::unique_ptr<asio::ip::tcp::acceptor> acceptor;
    std::thread io_thread;

    std::mutex queue_mutex;
    std::condition_variable queue_cv;
    std::deque<std::shared_ptr<queued_command>> command_queue;
    std::deque<input_event> injected_keys;
    std::vector<std::shared_ptr<key_settle_waiter>> settle_waiters;
    std::atomic<bool> has_pending_commands{ false };
    std::atomic<bool> has_ready_settle_waiters{ false };

    std::mutex error_mutex;
    std::uint64_t next_error_seq = 1;
    std::uint64_t next_zeus_sequence = 0;
    std::deque<buffered_debugmsg> errors;

    std::atomic<bool> pumping_main_thread{ false };
};

bridge_state &state();

bool is_loopback_host( const std::string &host );
std::string generate_random_token();
std::string json_rpc_result( const std::string &id_json, const std::string &result_json );
std::string json_rpc_error( const std::string &id_json, int code, const std::string &message );
bool is_world_ready( WORLD **world_out = nullptr, ccb::sim::WorldRuntime **rt_out = nullptr );
void write_point_obj( JsonOut &js, const std::string &name, const tripoint_bub_ms &p );
void write_point_obj( JsonOut &js, const std::string &name, const tripoint_abs_ms &p );
void write_status_fields( JsonOut &js );
void resolve_waiter( const std::shared_ptr<key_settle_waiter> &waiter, bool settled,
                     bool timed_out );
bool append_key_token( const std::string &token, std::deque<input_event> &out, std::string &error );

std::string handle_ping();
std::string handle_status();
std::string handle_drain_errors();
std::string handle_screen_text();
std::string handle_screenshot( const JsonObject &params );
std::string handle_snapshot( const JsonObject &params );
std::string handle_eval_lua( const JsonObject &params );
std::string handle_reload_lua();
std::string handle_debug_action( const JsonObject &params );
void write_world_coord( JsonOut &js, const std::string &name,
                        const ccb::protocol::world_coord &p );
ccb::protocol::world_coord resolve_target_coord( const JsonObject &params,
        const ccb::protocol::world_coord &base );
std::string handle_controller( const JsonObject &params );
ccb::protocol::world_coord resolve_play_coord( const JsonObject &params, const char *sub_key,
        const ccb::protocol::world_coord &base );
std::string handle_play_command( const JsonObject &params );
std::string handle_step_turn( const JsonObject &params );
ccb::sim::prompts::ScriptedPromptQueueDriver &dev_bridge_prompt_handler();

class ScopedDevBridgePromptHooks
{
    public:
        ScopedDevBridgePromptHooks() noexcept :
            sim_guard_( &dev_bridge_prompt_handler() ) {}

    private:
        ccb::sim::prompts::ScopedScriptedPromptDriver sim_guard_;
};

std::string handle_prompt_control( const JsonObject &params );
std::string handle_zeus_inspect( const JsonObject &params );
std::string handle_zeus_command( const JsonObject &params );
std::string handle_world_view( const JsonObject &params );
void execute_queued_command( const std::shared_ptr<queued_command> &cmd );
std::string process_rpc_line( const std::string &line );
void handle_client_socket( asio::ip::tcp::socket sock );
bool write_info_file( const std::string &path, const std::string &host, std::uint16_t port,
                      const std::string &token, std::string &error );

} // namespace ccb::internal::dev_bridge_split

#endif // CATA_SRC_DEV_BRIDGE_INTERNAL_H
