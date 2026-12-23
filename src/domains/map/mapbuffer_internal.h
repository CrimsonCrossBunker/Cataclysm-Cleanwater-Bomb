#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAPBUFFER_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_MAPBUFFER_INTERNAL_H

#include <cstddef>
#include <cstdint>
#include <string>

#include "domains/map/mapbuffer.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"

struct mapbuffer::prepared_quad_write {
    tripoint_abs_omt om_addr;
    cata_path dirname;
    cata_path filename;
    std::string entry_name;
    std::string payload;
    std::uint64_t payload_hash = 0;
    std::array<mapbuffer::saved_submap_stamp, 4> clean_slots{};
    bool clean_eligible = false;
    bool remove = false;
};

struct mapbuffer::quad_batch_stats {
    double scan_ms = 0.0;
    double sort_ms = 0.0;
    double par_ms = 0.0;
    double ser_ms = 0.0;
    std::size_t total_quads = 0;
    std::size_t uniform_skipped = 0;
    std::size_t non_uniform_quads = 0;
    std::size_t par_jobs = 0;
    std::size_t ser_jobs = 0;
    std::size_t dispatched = 0;
    std::size_t skipped_unchanged = 0;
    std::size_t skipped_clean_revision = 0;
    std::size_t payload_bytes = 0;
};

#endif // CATA_SRC_DOMAINS_MAP_MAPBUFFER_INTERNAL_H
