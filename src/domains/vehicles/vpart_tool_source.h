#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VPART_TOOL_SOURCE_H
#define CATA_SRC_DOMAINS_VEHICLES_VPART_TOOL_SOURCE_H

#include <cstdint>

#include "item.h"

// get_tools() deduplicates by item and discards which part supplied each; reservation
// needs the pairing, so this is the undeduplicated view beside it.
struct vpart_tool_source {
    item tool;
    int hotkey = -1;
    int part_index = -1;
    int64_t part_base_uid = 0;
};

#endif // CATA_SRC_DOMAINS_VEHICLES_VPART_TOOL_SOURCE_H
