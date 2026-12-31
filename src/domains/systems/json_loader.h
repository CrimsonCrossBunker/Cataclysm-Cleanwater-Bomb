#pragma once
#ifndef CATA_SRC_JSON_LOADER_H
#define CATA_SRC_JSON_LOADER_H

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/path_info.h"
#include "domains/systems/flexbuffer_json.h"

class json_loader
{
    public:
        struct preloaded_json_file {
            std::filesystem::path disk_path;
            std::uint64_t file_size = 0;
            std::int64_t file_mtime_ms = 0;
            bool stat_ok = false;
            std::optional<JsonValue> value;
            std::exception_ptr error;
        };

        // Create a JsonValue from the given json source file, optionally starting parsing
        // at the given offset in the file (eg. because it starts with some non-json
        // content like a version header). Throws if the file cannot be found or fails to parse.
        static JsonValue from_path( const cata_path &source_file ) noexcept( false );
        static void preload_paths_batch( const std::vector<cata_path> &source_files,
                                         std::size_t begin_idx, std::size_t end_idx,
                                         std::vector<preloaded_json_file> &out );
        static JsonValue from_path_at_offset( const cata_path &source_file,
                                              size_t offset = 0 ) noexcept( false );
        // Thread-safe stateless file parse bypassing the mutable per-world disk cache map.
        static JsonValue from_path_uncached( const std::filesystem::path &source_file,
                                             size_t offset = 0 ) noexcept( false );

        // Like json_loader::from_path, except does not throw if the file does not exist. It will still throw if the json cannot be parsed.
        static std::optional<JsonValue> from_path_opt( const cata_path &source_file ) noexcept( false );
        static std::optional<JsonValue> from_path_at_offset_opt( const cata_path &source_file,
                size_t offset = 0 ) noexcept( false );

        // Like json_loader::from_path, except instead of parsing data from a file, will parse data from a string in memory.
        static JsonValue from_string( std::string data ) noexcept( false );
        static JsonValue from_string_at_offset( std::string data,
                                                size_t offset ) noexcept( false );
        static std::optional<JsonValue> from_string_opt( std::string const &data ) noexcept( false );

        // Wrap an already-built binary FlexBuffer without JSON serialization or text parsing.
        static JsonValue from_flexbuffer( std::vector<uint8_t> buffer ) noexcept( false );
        static JsonValue from_flexbuffer_slice( std::shared_ptr<const std::string> owner,
                                                size_t offset, size_t size ) noexcept( false );
        static void clear_caches();

};

#endif // CATA_SRC_JSON_LOADER_H
