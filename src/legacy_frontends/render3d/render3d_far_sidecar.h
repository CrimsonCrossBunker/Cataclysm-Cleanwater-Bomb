#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_FAR_SIDECAR_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_FAR_SIDECAR_H

#if defined(TILES)

#include "legacy_frontends/render3d/render3d_internal.h"

namespace render3d::detail
{

struct far_sidecar_reader {
    const uint8_t *at = nullptr;
    const uint8_t *end = nullptr;
    bool u8( uint8_t &out );
    bool u16( uint16_t &out );
    bool u32( uint32_t &out );
    bool i32( int32_t &out );
};

uint64_t far_sidecar_hash( const std::vector<uint8_t> &payload );
tripoint_abs_sm far_sidecar_submap( const tripoint_abs_omt &om_addr, int z, int slot );
void far_sidecar_encode_submap( std::vector<uint8_t> &out,
                                const distant_terrain_snapshot &snapshot );
bool far_sidecar_decode_submap( far_sidecar_reader &reader,
                                distant_terrain_snapshot &snapshot );
bool far_sidecar_read( const tripoint_abs_omt &om_addr, std::vector<uint8_t> &payload,
                       uint64_t &hash );
bool far_sidecar_write( const tripoint_abs_omt &om_addr, const std::vector<uint8_t> &payload );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_FAR_SIDECAR_H
