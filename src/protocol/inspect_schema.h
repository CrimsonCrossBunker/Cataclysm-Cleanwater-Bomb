#pragma once
#ifndef CATA_SRC_PROTOCOL_INSPECT_SCHEMA_H
#define CATA_SRC_PROTOCOL_INSPECT_SCHEMA_H

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "protocol/handles.h"

namespace ccb::protocol
{

using property_value = std::variant<bool, std::int64_t, double, std::string, world_coord>;

struct property_field {
    std::string key;
    std::string label;
    std::string category;
    property_value value;
    bool read_only = false;
};

struct inspect_snapshot {
    world_target target;
    std::string type_id;
    std::string display_name;
    std::vector<property_field> fields;
};

struct property_patch {
    std::string key;
    property_value value;
};

} // namespace ccb::protocol

#endif // CATA_SRC_PROTOCOL_INSPECT_SCHEMA_H
