#pragma once
#ifndef CATA_SRC_HORDE_ENTITY_H
#define CATA_SRC_HORDE_ENTITY_H

#include <cstdint>
#include <memory>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "core/monster_fwd.h"
#include "domains/systems/type_id.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "sim/scripting/domain_script_types.h"
#endif

struct mtype;

// This represents a single entity that moves around at overmap scale.
// It needs to spawn the related monster, ideally with any notable details intact.
// TODO: There are a LOT of these stored in each overmap, leading to significant memory pressure.
// Need to investigate reducing the size of members pretty agresively.
struct horde_entity {
    // Create a heavy entity based on an existing monster.
    explicit horde_entity( const monster &original );
    // Create a lightweight entity based on a monster id.
    explicit horde_entity( const mtype_id &original );
    horde_entity( horde_entity && ) noexcept;
    horde_entity &operator=( horde_entity && ) noexcept;
    ~horde_entity();
    // Retrieve the mtype whether it's a light or heavy entity.
    const mtype *get_type() const;
    bool is_active() const;
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    std::uint64_t lua_identity() const noexcept {
        return lua_identity_.value();
    }
#endif

    // Data here related to processing while acting as a horde entity.
    // a glaring omission is location, the parent horde container knows that.
    // TODO: There are a LOT of horde_entity instances, and destination is a large proportion of it,
    // investigate making it smaller.
    tripoint_abs_ms destination;
    // Shrink this one too?
    int tracking_intensity = 0;
    // Not sure how to shrink this?
    time_point last_processed;
    // Same here, this could probably be a byte.
    int moves = 0;
    mtype_int_id type_id;
    // If this monster was never spawned, this member can be empty.
    // If it was, it has this populated to capture all the random bits of state that a monster can accumulate.
    // The vast majority of entities in an overmap have never actually been spawned,
    // meaning they don't have this member populated.
    // This could be a 16-bit index instead of a 32-to-64-bit+ unique_pointer
    std::unique_ptr<monster> monster_data;
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    ccb::sim::scripting::NativeObjectIdentity lua_identity_;
#endif
};

#endif // CATA_SRC_HORDE_ENTITY_H
