#include "legacy_frontends/tileset_bridge.h"

#include "domains/systems/cached_options.h"

#if defined(TILES)
    #include <memory>

    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/screen_shake.h"
    #include "legacy_frontends/sdl/sdltiles.h"
    #include "legacy_frontends/sdl/smooth_camera.h"
    #include "legacy_frontends/sdl/smooth_entities.h"
    #include "legacy_frontends/sdl/tile_category.h"
#elif !(defined(WIN32) || defined(CYGWIN)) && !defined(HEADLESS)
    #include <curses.h>
#endif

namespace ccb::legacy_frontends
{

bool is_tileset_build_enabled()
{
#if defined(TILES)
    return true;
#else
    return false;
#endif
}

bool is_tileset_render_active()
{
#if defined(TILES)
    return use_tiles && static_cast<bool>( tilecontext );
#else
    return false;
#endif
}

void load_tileset_bridge()
{
#if defined(TILES)
    load_tileset();
#endif
}

void sync_tileset_zoom_bridge( const int tileset_zoom, const int overmap_zoom )
{
#if defined(TILES)
    smooth_terrain_zoom_set_target( tileset_zoom, /*snap=*/true );
    rescale_tileset( tileset_zoom );
    smooth_overmap_zoom_set_target( overmap_zoom, /*snap=*/true );
    if( overmap_tilecontext ) {
        overmap_tilecontext->set_draw_scale( overmap_zoom );
    }
#else
    ( void )tileset_zoom;
    ( void )overmap_zoom;
#endif
}

std::string find_bullet_sprite_id_bridge( const std::string &item_type_id,
        const bool is_thrown,
        const std::string &ammo_type_id )
{
#if defined(TILES)
    const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe();
    if( !ctx ) {
        return {};
    }
    if( !item_type_id.empty() ) {
        std::string resolved = ctx->find_bullet_sprite_id(
                                   "animation_bullet_" + item_type_id, TILE_CATEGORY::BULLET );
        if( !resolved.empty() ) {
            return resolved;
        }
        if( is_thrown ) {
            resolved = ctx->find_bullet_sprite_id( item_type_id, TILE_CATEGORY::ITEM );
            if( !resolved.empty() ) {
                return resolved;
            }
        }
    }
    if( !ammo_type_id.empty() ) {
        std::string resolved = ctx->find_bullet_sprite_id(
                                   "animation_bullet_" + ammo_type_id, TILE_CATEGORY::BULLET );
        if( !resolved.empty() ) {
            return resolved;
        }
    }
    return {};
#else
    ( void )item_type_id;
    ( void )is_thrown;
    ( void )ammo_type_id;
    return {};
#endif
}

void mark_tileset_draw_cache_dirty_bridge()
{
#if defined(TILES)
    if( const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe() ) {
        ctx->set_draw_cache_dirty();
    }
#endif
}

bool has_gliding_or_shake_anim_bridge()
{
#if defined(TILES)
    return ( tilecontext &&
             ( tilecontext->has_creature_anim() ||
               tilecontext->has_explosion_light_anim() ||
               screen_shake_active() ) ) ||
           smooth_terrain_camera_active() || smooth_entities_active();
#else
    return false;
#endif
}

bool void_tileset_async_anim_bridge()
{
#if defined(TILES)
    return tilecontext ? tilecontext->void_async_anim() : false;
#else
    return false;
#endif
}

bool has_blinking_minimap_bridge()
{
#if defined(TILES)
    return tilecontext && tilecontext->has_blinking_minimap();
#else
    return false;
#endif
}

bool expire_tileset_hit_animations_bridge()
{
#if defined(TILES)
    return tilecontext && tilecontext->expire_hit_animations();
#else
    return false;
#endif
}

bool has_tileset_pending_hit_or_async_anim_bridge()
{
#if defined(TILES)
    return tilecontext && tilecontext->has_pending_hit_or_async_anim();
#else
    return false;
#endif
}

bool has_animated_tiles_bridge()
{
#if defined(TILES)
    return tilecontext && tilecontext->has_animated_tiles();
#else
    return false;
#endif
}

void start_creature_move_anim_bridge( const tripoint_abs_ms &old_pos,
                                      const tripoint_abs_ms &new_pos,
                                      const bool is_avatar )
{
#if defined(TILES)
    if( tilecontext ) {
        tilecontext->start_creature_move_anim( old_pos, new_pos, is_avatar );
    }
#else
    static_cast<void>( old_pos );
    static_cast<void>( new_pos );
    static_cast<void>( is_avatar );
#endif
}

void shutdown_curses_on_crash()
{
#if !(defined(WIN32) || defined(TILES)) && !defined(CYGWIN) && !defined(HEADLESS)
    endwin();
#endif
}

} // namespace ccb::legacy_frontends
