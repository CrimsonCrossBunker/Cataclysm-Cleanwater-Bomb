#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_FINITE_WATER_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_FINITE_WATER_INTERNAL_H

#include <map> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "core/map_fwd.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export

class submap;

namespace finite_water::split
{

enum class tile_water_kind {
    not_water,
    natural_fresh,
    natural_salt,
    natural_other,
    channel_fresh,
    channel_salt,
    channel_dry,
    pond_water,
    pond_dry,
    salt_pond_water,
    salt_pond_dry,
    other_water,
    other_dry,
};

struct tile_location {
    submap *sm = nullptr;
    point_sm_ms local;
    tripoint_bub_ms bub;
    bool in_bubble = false;
};

bool locate_tile( const map &here, const tripoint_abs_ms &p, tile_location &loc );
ter_id terrain_at( const map &here, const tripoint_abs_ms &p );
bool is_pond_or_pool_ter( const ter_id &tid );
bool is_fresh_channel_ter( const ter_id &tid );
bool is_salt_channel_ter( const ter_id &tid );
bool is_channel_ter( const ter_id &tid );
bool is_legacy_pool_ter( const ter_id &tid );
itype_id canonical_liquid_id( const itype_id &liquid );
tile_water_kind classify_uncached( map &here, const tripoint_abs_ms &p );
tile_water_kind classify_uncached_readonly( const map &here, const tripoint_abs_ms &p );

class tile_classifier
{
    public:
        explicit tile_classifier( const map &here ) : here( here ) {}

        tile_water_kind get( const tripoint_abs_ms &p );

    private:
        const map &here;
        std::map<tripoint_abs_ms, tile_water_kind> cache;
};

int tile_water_charges( map &here, const tripoint_abs_ms &p );
bool set_water_charges( map &here, const tripoint_abs_ms &p, int charges,
                        const itype_id &liquid_id );
itype_id finite_liquid_id_at( map &here, const tripoint_abs_ms &p, tile_water_kind kind );
bool belongs_to_finite_body( map &here, const tripoint_abs_ms &p, tile_water_kind kind,
                             const itype_id &liquid_id );
int capacity_at( map &here, const tripoint_abs_ms &p );
void set_channel_flow_state( map &here, const std::vector<tripoint_abs_ms> &tiles,
                             bool flowing, bool salt );

} // namespace finite_water::split

#endif // CATA_SRC_DOMAINS_MAP_FINITE_WATER_INTERNAL_H
