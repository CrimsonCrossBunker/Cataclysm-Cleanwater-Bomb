#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"
#include "legacy_frontends/sdl/cata_tiles_subtile.h"

#include <optional>
#include <string>
#include <string_view>

#include "avatar.h"
#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/mtype.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/itype.h"
#include "domains/map/field.h"
#include "domains/map/map.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_memory.h"
#include "domains/map/maptile_fwd.h"
#include "domains/systems/profiling.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/sdl/sdl_gamepad.h"

void cata_tiles::refresh_dynamic_draw_cache( const tripoint_bub_ms &center, const int draw_min_z,
        const int min_row, const int max_row )
{
    CATA_PROFILE_SCOPE_NAMED( "tiles.dynamic_cache_refresh" );
    map &here = get_map();
    const avatar &you = get_avatar();
    for( int zlevel = center.z(); zlevel >= draw_min_z; --zlevel ) {
        for( int row = min_row; row < max_row; ++row ) {
            draw_points_cache_t::row_vec *points = draw_points_cache_.tiles[zlevel].find( row );
            if( !points ) {
                continue;
            }
            for( const std::size_t index : points->sprite_indices() ) {
                refresh_dynamic_tile_entry( here, you, ( *points )[index] );
            }
        }
    }
}

void cata_tiles::refresh_dynamic_tile_entry( map &here, const avatar & /*you*/,
        tile_render_info &tri )
{
    tile_render_info::sprite *const var = &std::get<tile_render_info::sprite>( tri.var );
    if( !var->invisible[0] ) {
        const field &f = here.field_at( tri.view.pos );
        const field_type_id disp_fld = f.displayed_field_type();
        var->set_field_content( disp_fld ? disp_fld : fd_null,
                                disp_fld ? f.displayed_intensity() : 0 );
        if( ccb::domains::maps::sees_some_items( here, tri.view.pos, get_player_character() ) ) {
            const maptile &tile = here.maptile_at( tri.view.pos );
            const int count = static_cast<int>( tile.get_item_count() );
            if( count > 0 ) {
                const item &itm = tile.get_uppermost_item();
                const mtype *const mon = ccb::domains::items::get_mtype( itm );
                var->set_item_content(
                    itm.typeId(),
                    mon ? mon->id : mtype_id::NULL_ID(),
                    ccb::domains::items::has_itype_variant( itm ) ?
                    ccb::domains::items::itype_variant( itm ).id : std::string{},
                    count, true, itm.get_color_grading_mask() );
            } else {
                var->set_item_content( itype_id::NULL_ID(), mtype_id::NULL_ID(),
                                       std::string{}, count, true );
            }
        } else {
            var->set_item_content( itype_id::NULL_ID(), mtype_id::NULL_ID(),
                                   std::string{}, 0, false );
        }
    }

    if( !vpart_override.empty() ) {
        const auto ov = vpart_override.find( tri.view.pos );
        if( ov != vpart_override.end() && std::get<0>( ov->second ) ) {
            const char part_mod = std::get<1>( ov->second );
            var->set_vpart_content( std::get<0>( ov->second ),
                                    part_mod == 1 ? open_ : part_mod == 2 ? broken : 0,
                                    angle_to_dir4( std::get<2>( ov->second ) - 270_degrees ),
                                    std::string{}, std::string{}, std::get<3>( ov->second ) != 0,
                                    std::nullopt );
            return;
        }
    }
    if( !var->invisible[0] ) {
        const optional_vpart_position ovp = here.veh_at( tri.view.pos );
        if( ovp ) {
            const vehicle &veh = ovp->vehicle();
            if( veh.is_subtile() ) {
                capture_subtile_vpart( ovp, tri, var, get_vpart_tint( veh, ovp->mount_pos3() ) );
                if( !var->vpart_content.is_null() ) {
                    return;
                }
            } else {
                const vpart_display vd =
                    ccb::domains::vehicles::interaction::get_display_of_tile( veh, ovp->mount_pos3() );
                if( !vd.id.is_null() ) {
                    var->set_vpart_content(
                        vd.id, vd.is_open ? open_ : vd.is_broken ? broken : 0,
                        angle_to_dir4( veh.face.dir() - 270_degrees ),
                        vd.variant.id, vd.carried_furn, vd.has_cargo,
                        get_vpart_tint( veh, ovp->mount_pos3() ) );
                    return;
                }
            }
        }
    } else {
        const memorized_tile &t = get_vpart_memory_at( here.get_abs( tri.view.pos ) );
        std::string_view tid = t.get_dec_id();
        if( !tid.empty() ) {
            std::string_view tvar;
            const size_t sep = tid.find( vehicles::variant_separator );
            if( sep != std::string::npos ) {
                tvar = tid.substr( sep + 1 );
                tid = tid.substr( 0, sep );
            }
            var->set_vpart_content(
                vpart_id( std::string( tid ) ), t.get_dec_subtile(),
                t.get_dec_rotation(), std::string( tvar ), std::string{}, false, std::nullopt );
            capture_memorized_subtile_vparts( t, tri, var );
            return;
        }
    }
    var->set_vpart_content( vpart_id::NULL_ID(), 0, 0, std::string{}, std::string{}, false,
                            std::nullopt );
}

void cata_tiles::draw_active_map_animations( const avatar &you, const tripoint_bub_ms &center,
        std::multimap<point, formatted_text> &overlay_strings )
{
    if( !in_animation ) {
        if( you.mind().view_offset != tripoint_rel_ms::zero && !you.body_state().in_vehicle ) {
            draw_from_id_string( "cursor", TILE_CATEGORY::NONE, empty_string,
                                 tripoint_bub_ms( g->ter_view_p.xy(), center.z() ), 0, 0,
                                 lit_level::LIT, false );
        }
        return;
    }
    if( do_draw_explosion ) {
        draw_explosion_frame();
    }
    if( do_draw_custom_explosion ) {
        draw_custom_explosion_frame();
    }
    if( has_explosion_light_anim() ) {
        draw_explosion_light_frame( center.z() );
    }
    if( do_draw_bullet ) {
        draw_bullet_frame();
    }
    if( has_bullet_anim() ) {
        draw_bullet_anim_frame( center.z() );
    }
    if( do_draw_hit ) {
        void_hit();
        if( do_draw_hit ) {
            draw_hit_frame();
        }
    }
    if( do_draw_line ) {
        draw_line();
        void_line();
    }
    if( do_draw_weather ) {
        draw_weather_frame();
        void_weather();
    }
    if( do_draw_sct ) {
        draw_sct_frame( overlay_strings );
        void_sct();
    }
    if( has_sct() ) {
        draw_sct_frame( center.z(), overlay_strings );
    }
    if( do_draw_zones ) {
        draw_zones_frame();
        void_zones();
    }
    if( do_draw_cursor ) {
        draw_cursor();
        void_cursor();
    }
    if( do_draw_highlight ) {
        draw_highlight();
        void_highlight();
    }
    if( has_highlight() ) {
        draw_highlights( center.z() );
    }
    if( do_draw_async_anim ) {
        draw_async_anim();
    }
}

void cata_tiles::draw_post_layer_animations( const avatar &you, const tripoint_bub_ms &center,
        const half_open_rectangle<point> &top_any_tile_range,
        std::multimap<point, formatted_text> &overlay_strings )
{
    const point half_tile( tile_width / 2, 0 );
    if( !monster_override.empty() ) {
        for( int row = top_any_tile_range.p_min.y; row < top_any_tile_range.p_max.y; ++row ) {
            draw_points_cache_t::row_vec *points = draw_points_cache_.tiles[center.z()].find( row );
            if( !points ) {
                continue;
            }
            for( const std::size_t index : points->sprite_indices() ) {
                const tile_render_info &p = ( *points )[index];
                const auto mon_override = monster_override.find( p.view.pos );
                if( mon_override == monster_override.end() ) {
                    continue;
                }
                const int count = std::get<1>( mon_override->second );
                const bool more = std::get<2>( mon_override->second );
                if( count > 1 || more ) {
                    std::string text = "x" + std::to_string( count );
                    if( more ) {
                        text += "+";
                    }
                    overlay_strings.emplace( player_to_screen( p.view.pos.xy() ) + half_tile,
                                             formatted_text( text, catacurses::red, direction::NORTH ) );
                }
            }
        }
    }

    void_radiation_override();
    void_terrain_override();
    void_furniture_override();
    void_graffiti_override();
    void_trap_override();
    void_field_override();
    void_item_override();
    void_vpart_override();
    void_monster_override();

    in_animation = do_draw_explosion || do_draw_custom_explosion || has_explosion_light_anim() ||
                   has_bullet_anim() || do_draw_bullet || do_draw_hit || do_draw_line ||
                   do_draw_cursor || do_draw_highlight || do_draw_weather || do_draw_sct ||
                   do_draw_zones || do_draw_async_anim || has_sct() || has_highlight();
    draw_footsteps_frame( center );
    draw_active_map_animations( you, center, overlay_strings );

    if( you.body_state().controlling_vehicle ) {
        const std::optional<tripoint_rel_ms> indicator_offset = g->get_veh_dir_indicator_location( true );
        if( indicator_offset ) {
            draw_from_id_string( "cursor", TILE_CATEGORY::NONE, empty_string,
                                 tripoint_bub_ms( you.pos_bub().xy(), center.z() ) + indicator_offset->xy(),
                                 0, 0, lit_level::LIT, false );
        }
    }
    if( gamepad::is_active() ) {
        const gamepad::direction dir = gamepad::get_left_stick_direction();
        if( dir != gamepad::direction::NONE ) {
            const tripoint offset = gamepad::direction_to_offset( dir );
            const tripoint_bub_ms indicator_pos = you.pos_bub() + tripoint_rel_ms( offset.x, offset.y, 0 );
            draw_from_id_string( "cursor", TILE_CATEGORY::NONE, empty_string,
                                 tripoint_bub_ms( indicator_pos.xy(), center.z() ),
                                 0, 0, lit_level::LIT, false );
        }
    }
}

#endif // TILES
