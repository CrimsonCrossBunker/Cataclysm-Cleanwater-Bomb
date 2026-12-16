#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_TERRAIN_TRAITS_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_TERRAIN_TRAITS_H

#if defined(TILES)

#include <array>
#include <bitset>
#include <memory>
#include <optional>
#include <string>

#include "domains/map/map.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/render3d/render3d_context.h"

class Character;
using avatar = Character;
class cata_tiles;
class map;
class tileset;
struct furn_t;
struct map_data_common_t;
struct ter_t;

namespace render3d::detail
{

void terrain_color( int id, float &r, float &g, float &b );
void grade_fallback_color( const std::optional<color_grading_mask> &mask,
                           float &r, float &g, float &b );
SDL_GPUTexture *gpu_texture_of( SDL_Texture *tex );
bool fill_sprite_info( const texture_draw_data &td, sprite_info &out );
bool door_or_window( const ter_t &t );
bool joins_wall_line( const ter_t &t );
bool wall_opening( const ter_t &t );
bool empty_frame_terrain( const ter_t &t );
bool wall_terrain( const ter_t &t );
bool building_wall_assembly( const ter_t &t );
bool flat_utility_terrain( const ter_t &t, int z );
bool upright_equipment_terrain( const ter_t &t );
bool skip_untextured_terrain_surface( const ter_t &t );
terrain_class make_terrain_class( const ter_t &t );
const terrain_class &terrain_class_of( const ter_t &t );
bool flat_furniture( const furn_t &f );
bool wants_layered_face( const map_data_common_t &d );
template<typename TerAt>
const ter_t *panel_run_end( const tripoint_bub_ms &p, const point &step,
                            const TerAt &get_ter, tripoint_bub_ms &wall_pos )
{
    tripoint_bub_ms q = p;
    for( ;; ) {
        q += step;
        if( !get_map().inbounds( q ) ) {
            return nullptr;
        }
        const ter_t *nt = get_ter( q );
        if( nt == nullptr ) {
            return nullptr;
        }
        if( door_or_window( *nt ) || wall_opening( *nt ) ) {
            continue;
        }
        if( !wall_terrain( *nt ) ) {
            return nullptr;
        }
        wall_pos = q;
        return nt;
    }
}
sprite_info wall_slice( const sprite_info &s, float z0, float z1 );
uint8_t memory_conn_mask( int subtile, int rotation );
sprite_lookup_cache &sprite_cache();
std::shared_ptr<const tileset> &sprite_cache_tileset();
structure_traits_cache &structure_traits_cache_store();
void clear_sprite_lookup_cache();
void retain_frame_texture( const std::shared_ptr<SDL_Texture> &texture );
bool lookup_sprite_layers_3d( cata_tiles *tiles, const std::string &id,
                              TILE_CATEGORY cat, const tripoint_bub_ms &p,
                              int subtile, int rota, bool force_rota,
                              sprite_lookup_3d &out, const std::string &variant = "",
                              const std::optional<color_grading_mask> &requested_mask = std::nullopt,
                              bool frozen_fallback = false,
                              std::shared_ptr<SDL_Texture> *fg_owner = nullptr,
                              std::shared_ptr<SDL_Texture> *bg_owner = nullptr );
bool lookup_sprite( cata_tiles *tiles, const std::string &id, TILE_CATEGORY cat,
                    const tripoint_bub_ms &p, sprite_info &out, int rot = 0,
                    int *rot4_out = nullptr, const std::string &variant = "",
                    const std::optional<color_grading_mask> &mask = std::nullopt,
                    bool frozen_fallback = false );
bool nv_tint_active();
void clear_orientation_cache();
void terrain_rota_subtile_cached( cata_tiles *tiles, map &here, const avatar &you,
                                  const tripoint_bub_ms &p, int &rota, int &subtile );
uint8_t terrain_connections_cached( map &here, const avatar &you,
                                    const tripoint_bub_ms &p,
                                    const std::bitset<NUM_TERCONN> &connect_groups,
                                    bool include_wall_surfaces );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_TERRAIN_TRAITS_H
