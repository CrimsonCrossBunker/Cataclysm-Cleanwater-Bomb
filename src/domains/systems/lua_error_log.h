#pragma once
#ifndef CATA_SRC_DOMAINS_SYSTEMS_LUA_ERROR_LOG_H
#define CATA_SRC_DOMAINS_SYSTEMS_LUA_ERROR_LOG_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace debug_menu
{

enum class lua_error_notify_mode : int {
    popup = 0,
    notice = 1,
    silent = 2
};

struct lua_error_entry {
    std::string mod_id;
    std::string handler;
    std::string source;
    std::string error;
    std::string traceback;
    std::string signature;
    std::uint64_t id = 0;
    std::uint64_t repeat_count = 1;
    std::int64_t first_turn = 0;
    std::int64_t last_turn = 0;
    std::int64_t first_seen_ms = 0;
    std::int64_t last_seen_ms = 0;
};

struct lua_error_record_request {
    std::string_view mod_id;
    std::string_view handler;
    std::string_view source;
    std::string_view error;
    std::string_view traceback;
    const ccb::sim::WorldRuntime *world = nullptr;
    bool notify_user = true;
};

class lua_error_log
{
    public:
        static lua_error_log &instance();
        static bool is_initialized() noexcept;

        // Always enabled regardless of debug_mode or debug_capture toggles.
        // Folds entries with the same (mod_id, source, handler, error) signature.
        // Returns true if this call created a new unique entry (first occurrence).
        bool record( const lua_error_record_request &req );

        std::vector<lua_error_entry> entries_snapshot() const;
        std::size_t entry_count() const noexcept;
        std::uint64_t total_occurrences() const noexcept;
        std::uint64_t unread_count() const noexcept;
        std::uint64_t generation() const noexcept;

        void mark_all_read();
        void clear();

        void set_max_entries( std::size_t max_entries );
        std::size_t max_entries() const noexcept;

        lua_error_notify_mode notify_mode() const;
        void set_notify_mode( lua_error_notify_mode mode );
        void clear_notify_mode_override();

        static std::string format_entry_text( const lua_error_entry &entry );
        static std::string format_markdown_report( const std::vector<lua_error_entry> &entries );
        static std::string format_json_report( const std::vector<lua_error_entry> &entries );
        static std::string notify_mode_id( lua_error_notify_mode mode ) noexcept;
        static lua_error_notify_mode parse_notify_mode( std::string_view value ) noexcept;
        static void split_error_and_traceback( std::string_view raw,
                                               std::string &error_out,
                                               std::string &traceback_out );

        static std::unique_ptr<lua_error_log> create_for_owner();
        ~lua_error_log();

        lua_error_log( const lua_error_log & ) = delete;
        lua_error_log &operator=( const lua_error_log & ) = delete;
        lua_error_log( lua_error_log && ) = delete;
        lua_error_log &operator=( lua_error_log && ) = delete;

    private:
        lua_error_log();

        struct impl;
        std::unique_ptr<impl> p;
};

} // namespace debug_menu

#endif // CATA_SRC_DOMAINS_SYSTEMS_LUA_ERROR_LOG_H
