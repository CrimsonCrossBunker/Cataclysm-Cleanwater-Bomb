#pragma once
#ifndef CATA_SRC_DOMAINS_SYSTEMS_FAST_FLEXBUFFER_PARSER_H
#define CATA_SRC_DOMAINS_SYSTEMS_FAST_FLEXBUFFER_PARSER_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ccb::systems
{

/**
 * Fast zero-AST streaming RFC-8259 JSON -> binary FlexBuffer parser.
 *
 * Accepts a bounded `[data, data + len)` slice directly (safe on non-null-terminated
 * read-only `mmap` views). Uses flat open-addressed key pooling via
 * `flexbuffers::Builder::ReuseValue` to match `flatbuffers::Parser::ParseFlexBuffer`
 * output semantics without `.fbs` IDL compiler overhead or per-token heap strings.
 *
 * Returns `false` without throwing on any syntax error, duplicate object key,
 * non-standard token, integer range overflow, or deep nesting so callers can
 * transparently fall back to `flatbuffers::Parser` + `TextJsonIn` diagnostics.
 */
bool try_parse_json_to_flexbuffer_fast( const char *data, std::size_t len,
                                        std::vector<std::uint8_t> &out_buffer );

/**
 * Parse `[buffer, buffer + len)` to binary FlexBuffer via the fast streaming parser,
 * falling back to `flatbuffers::Parser` + `TextJsonIn` error reporting when needed.
 */
std::vector<std::uint8_t> parse_json_slice_to_flexbuffer(
    const char *buffer, std::size_t len,
    const char *null_terminated_opt,
    const char *source_filename_opt );

} // namespace ccb::systems

#endif // CATA_SRC_DOMAINS_SYSTEMS_FAST_FLEXBUFFER_PARSER_H
