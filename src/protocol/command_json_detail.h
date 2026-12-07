#pragma once
#ifndef CATA_SRC_PROTOCOL_COMMAND_JSON_DETAIL_H
#define CATA_SRC_PROTOCOL_COMMAND_JSON_DETAIL_H

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "protocol/command.h"

namespace ccb::protocol::json_detail
{

struct JsonVal;
using JsonArray = std::vector<JsonVal>;
using JsonObject = std::vector<std::pair<std::string, JsonVal>>;

struct JsonVal {
    std::variant<std::monostate, bool, std::int64_t, std::string, JsonArray, JsonObject> data;

    bool is_null() const noexcept {
        return std::holds_alternative<std::monostate>( data );
    }
    const JsonObject *as_object() const noexcept {
        return std::get_if<JsonObject>( &data );
    }
    const JsonArray *as_array() const noexcept {
        return std::get_if<JsonArray>( &data );
    }
    const std::string *as_string() const noexcept {
        return std::get_if<std::string>( &data );
    }
    const bool *as_bool() const noexcept {
        return std::get_if<bool>( &data );
    }
    const std::int64_t *as_int() const noexcept {
        return std::get_if<std::int64_t>( &data );
    }
};

const JsonVal *find_field( const JsonObject &obj, const std::string &key );
bool read_req_int( const JsonObject &obj, const std::string &key, int &out, std::string &err );
bool read_req_i64( const JsonObject &obj, const std::string &key, std::int64_t &out,
                   std::string &err );
bool read_req_bool( const JsonObject &obj, const std::string &key, bool &out, std::string &err );
bool read_req_str( const JsonObject &obj, const std::string &key, std::string &out,
                   std::string &err );
bool read_opt_str( const JsonObject &obj, const std::string &key, std::string &out,
                   std::string &err );
bool read_opt_int( const JsonObject &obj, const std::string &key, int &out, std::string &err );
bool read_opt_bool( const JsonObject &obj, const std::string &key, bool &out, std::string &err );
bool decode_coord( const JsonVal &v, world_coord &out, std::string &err );
bool decode_opt_coord( const JsonObject &obj, const std::string &key,
                       std::optional<world_coord> &out, std::string &err );
bool decode_int_array( const JsonVal &v, std::vector<std::int64_t> &out, std::string &err );
bool decode_item_source_ref( const JsonObject &io, ItemSourceRef &out, std::string &err );

bool decode_choice_answers( const JsonObject &root, std::vector<ChoiceAnswer> &out,
                            std::string &err );
bool decode_choice_spec( const JsonVal &v, ChoiceSpec &out, std::string &err );
bool decode_extended_payload( const std::string &kind_s, const JsonObject &p,
                              WorldCommandPayload &out, std::string &err );

} // namespace ccb::protocol::json_detail

#endif // CATA_SRC_PROTOCOL_COMMAND_JSON_DETAIL_H
