#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_TILESET_BRIDGE_H
#define CATA_SRC_LEGACY_FRONTENDS_TILESET_BRIDGE_H

#include <string>

#include "domains/map/coords_fwd.h"

namespace ccb::legacy_frontends
{

bool is_tileset_build_enabled();
bool is_tileset_render_active();
void load_tileset_bridge();
void sync_tileset_zoom_bridge( int tileset_zoom, int overmap_zoom );
std::string find_bullet_sprite_id_bridge( const std::string &item_type_id,
        bool is_thrown,
        const std::string &ammo_type_id );
void mark_tileset_draw_cache_dirty_bridge();
bool has_gliding_or_shake_anim_bridge();
bool void_tileset_async_anim_bridge();
bool has_blinking_minimap_bridge();
bool expire_tileset_hit_animations_bridge();
bool has_tileset_pending_hit_or_async_anim_bridge();
bool has_animated_tiles_bridge();
void start_creature_move_anim_bridge( const tripoint_abs_ms &old_pos,
                                      const tripoint_abs_ms &new_pos,
                                      bool is_avatar );
void shutdown_curses_on_crash();

} // namespace ccb::legacy_frontends

#endif // CATA_SRC_LEGACY_FRONTENDS_TILESET_BRIDGE_H
