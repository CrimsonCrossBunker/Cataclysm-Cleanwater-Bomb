#pragma once
#ifndef CATA_SRC_MP_PROTOCOL_H
#define CATA_SRC_MP_PROTOCOL_H

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "protocol/command.h"

namespace cata_mp
{
inline constexpr int mp_protocol_version = 2;

enum class reject_code {
    protocol_mismatch,
    version_mismatch,
    mod_mismatch,
    wrong_password,
    world_mismatch,
    server_full,
    invalid_credentials,
    duplicate_session
};

const char *reject_code_str( reject_code code ) noexcept;
std::optional<reject_code> parse_reject_code( const std::string &code ) noexcept;
std::string build_reject_json( reject_code code, const std::string &reason );

// Deterministic 64-hex SHA-256 content hash over active mod entries in exact load order.
std::string compute_content_hash( const std::vector<std::string> &ordered_mods );

struct handshake_message {
    std::map<std::string, std::string> fields;
    std::optional<int> protocol_version;
    std::optional<bool> host_has_avatar;
    std::optional<int> max_players;
    std::optional<bool> resumed;
    std::optional<uint64_t> seq;
    std::optional<uint64_t> host_ms;
    bool has_mods = false;
    std::vector<std::string> mods;
};

// Handshakes are bounded separately from world snapshots.  Parse using CCB's
// JSON reader, including escaped Unicode and duplicate-key rejection.
bool read_handshake( const std::string &wire, std::map<std::string, std::string> &fields );
bool read_handshake_message( const std::string &wire, handshake_message &out );

// Only a recognized top-level bookkeeping message bypasses the turn budget.
// Attached world deltas and nested discriminator-looking fields do not qualify.
bool is_state_sync_message( const std::string &wire );
std::string wire_quote( const std::string &text );
std::string version_commit_id( const std::string &version );
std::string encode_game_packet( const std::string &json );
bool decode_game_packet( const std::string &packet, std::string &json );

// Exact wire JSON serialization for ccb::protocol::ChoiceSpec & ChoiceAnswer (SPEC §5.1).
std::string serialize_choice_request( uint64_t request_seq, const ccb::protocol::ChoiceSpec &spec );
bool deserialize_choice_request( const std::string &wire, uint64_t &request_seq,
                                 ccb::protocol::ChoiceSpec &spec );
std::string serialize_choice_response( uint64_t request_seq,
                                       const ccb::protocol::ChoiceAnswer &answer );
bool deserialize_choice_response( const std::string &wire, uint64_t &request_seq,
                                  ccb::protocol::ChoiceAnswer &answer );
} // namespace cata_mp
#endif
