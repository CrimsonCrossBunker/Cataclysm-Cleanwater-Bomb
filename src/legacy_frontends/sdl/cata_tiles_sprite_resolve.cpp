#if defined(TILES)

#include "legacy_frontends/render25d/render25d_capture.h"
#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/mtype.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapdata.h"
#include "domains/map/trap.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/weather_type.h"
#include "item.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sprite_variation.h"
#include "legacy_frontends/sdl/tile_lookup.h"

namespace
{

std::optional<texture_draw_data> make_texture_draw_data_3d( const texture *tile,
        std::shared_ptr<SDL_Texture> *owner )
{
    if( !tile ) {
        return std::nullopt;
    }
    std::shared_ptr<SDL_Texture> texture_ptr = tile->get_texture_ptr();
    SDL_Texture *const raw = texture_ptr.get();
    if( owner ) {
        *owner = std::move( texture_ptr );
    }
    const SDL_Rect rect = tile->get_source_rect();
    int buf_w = 0;
    int buf_h = 0;
    const SDL_PropertiesID props = SDL_GetTextureProperties( raw );
    if( props ) {
        buf_w = static_cast<int>( SDL_GetNumberProperty( props, SDL_PROP_TEXTURE_WIDTH_NUMBER, 0 ) );
        buf_h = static_cast<int>( SDL_GetNumberProperty( props, SDL_PROP_TEXTURE_HEIGHT_NUMBER, 0 ) );
    }
    const std::pair<float, float> uv0{ rect.x / static_cast<float>( buf_w ), rect.y / static_cast<float>( buf_h ) };
    const std::pair<float, float> uv1{ ( rect.x + rect.w ) / static_cast<float>( buf_w ), ( rect.y + rect.h ) / static_cast<float>( buf_h ) };
    return texture_draw_data{ raw, rect, uv0, uv1, tile->get_opaque_rect(),
                              tile->get_alpha_profile_3d() };
}

uint32_t normalize_wall_line_symbol( const uint32_t sym )
{
    switch( sym ) {
        case LINE_XOXO:
        case LINE_XOXO_UNICODE:
            return LINE_XOXO_C;
        case LINE_OXOX:
        case LINE_OXOX_UNICODE:
            return LINE_OXOX_C;
        case LINE_XXOO:
        case LINE_XXOO_UNICODE:
            return LINE_XXOO_C;
        case LINE_OXXO:
        case LINE_OXXO_UNICODE:
            return LINE_OXXO_C;
        case LINE_OOXX:
        case LINE_OOXX_UNICODE:
            return LINE_OOXX_C;
        case LINE_XOOX:
        case LINE_XOOX_UNICODE:
            return LINE_XOOX_C;
        case LINE_XXXO:
        case LINE_XXXO_UNICODE:
            return LINE_XXXO_C;
        case LINE_XXOX:
        case LINE_XXOX_UNICODE:
            return LINE_XXOX_C;
        case LINE_XOXX:
        case LINE_XOXX_UNICODE:
            return LINE_XOXX_C;
        case LINE_OXXX:
        case LINE_OXXX_UNICODE:
            return LINE_OXXX_C;
        case LINE_XXXX:
        case LINE_XXXX_UNICODE:
            return LINE_XXXX_C;
        default:
            return sym;
    }
}

void lookup_ascii_symbol_for_category( const std::string &id, const std::string &found_id,
                                       TILE_CATEGORY category, int &subtile, int &rota,
                                       lit_level ll, const std::string &variant,
                                       season_type season,
                                       bool &is_linear, uint32_t &sym, nc_color &col )
{
    if( category == TILE_CATEGORY::FURNITURE ) {
        const furn_str_id fid( found_id );
        if( fid.is_valid() ) {
            sym = fid.obj().symbol( season );
            col = fid.obj().color( season );
        }
    } else if( category == TILE_CATEGORY::TERRAIN ) {
        const ter_str_id tid( found_id );
        if( tid.is_valid() ) {
            sym = tid.obj().symbol( season );
            col = tid.obj().color( season );
        }
    } else if( category == TILE_CATEGORY::MONSTER ) {
        const mtype_id mid( found_id );
        if( mid.is_valid() ) {
            sym = UTF8_getch( mid.obj().sym );
            col = mid.obj().color;
        }
    } else if( category == TILE_CATEGORY::VEHICLE_PART ) {
        const vpart_id vpid( string_starts_with( found_id, "vp_" ) ? found_id.substr( 3 ) : found_id );
        if( !vpid.is_valid() ) {
            if( ll != lit_level::MEMORIZED ) {
                debugmsg( "invalid vpart_id '%s'", vpid.str() );
            }
            return;
        }
        const vpart_info &vpi = *vpid;
        if( vpi.variants.count( variant ) ) {
            const vpart_variant &vv = vpi.variants.at( variant );
            sym = subtile == open_ ? '\'' : vv.get_symbol_curses( 90_degrees * rota, subtile == broken );
            col = vpi.color;
            subtile = -1;
            rota = 0;
        } else if( ll != lit_level::MEMORIZED ) {
            debugmsg( "invalid variant '%s' on vpart_id '%s'", variant, vpid.str() );
        }
    } else if( category == TILE_CATEGORY::FIELD ) {
        const field_type_id fid = field_type_id( found_id );
        sym = fid->get_intensity_level().symbol;
        col = fid->get_intensity_level().color;
    } else if( category == TILE_CATEGORY::TRAP ) {
        const trap_str_id tmp( found_id );
        if( tmp.is_valid() ) {
            sym = tmp.obj().sym;
            col = tmp.obj().color;
        }
    } else if( category == TILE_CATEGORY::ITEM ) {
        item tmp;
        if( string_starts_with( found_id, "corpse_" ) ) {
            tmp = item( itype_corpse, calendar::turn_zero );
        } else if( item::type_is_defined( itype_id( found_id ) ) ) {
            tmp = item( itype_id( found_id ), calendar::turn_zero );
        }
        if( !tmp.is_null() ) {
            if( !variant.empty() ) {
                ccb::domains::items::set_itype_variant( tmp, variant );
            } else {
                ccb::domains::items::clear_itype_variant( tmp );
            }
            sym = static_cast<uint8_t>( tmp.symbol().empty() ? ' ' : tmp.symbol().front() );
            col = tmp.color();
        }
    } else if( category == TILE_CATEGORY::OVERMAP_WEATHER ) {
        const weather_type_id weather_def( id );
        if( weather_def.is_valid() ) {
            sym = weather_def->symbol;
            col = weather_def->map_color;
        }
    } else if( category == TILE_CATEGORY::OVERMAP_VISION_LEVEL ) {
        const size_t id_end = id.find( '$' );
        const om_vision_level level = io::string_to_enum<om_vision_level>( id.substr( id_end + 1 ) );
        const oter_vision_id vision_id( id.substr( 0, id_end ) );
        if( const oter_vision::level *viewed = vision_id->viewed( level ) ) {
            sym = viewed->symbol;
            col = viewed->color;
        }
    } else if( category == TILE_CATEGORY::OVERMAP_TERRAIN ) {
        const oter_type_str_id tmp( id );
        if( tmp.is_valid() ) {
            is_linear = tmp->is_linear();
            if( !is_linear ) {
                rota %= om_direction::size;
                sym = tmp->get_rotated( static_cast<om_direction::type>( rota ) )->get_uint32_symbol();
            } else {
                sym = tmp->get_uint32_symbol();
            }
            col = tmp->get_color();
        }
    } else if( category == TILE_CATEGORY::OVERMAP_NOTE ) {
        sym = static_cast<uint8_t>( id[5] );
        col = color_from_string( id.substr( 7, id.length() - 1 ) );
    }
    sym = normalize_wall_line_symbol( sym );
}

} // namespace

bool cata_tiles::resolve_sprite_layers_3d( const std::string &id, TILE_CATEGORY category,
        const tripoint_bub_ms &p, int subtile, int rota, bool force_rota,
        sprite_layers_3d &out, const std::string &variant,
        const std::optional<color_grading_mask> &mask, const bool frozen_fallback )
{
    out = sprite_layers_3d{};
    std::optional<tile_lookup_res> res = find_tile_looks_like( id, category, variant );
    if( !res ) {
        return false;
    }
    const bool was_multitile = res->tile().multitile;
    if( subtile >= 0 && subtile < static_cast<int>( tile_lookup_frame::subtile_keys.size() ) &&
        was_multitile ) {
        const std::string &key = tile_lookup_frame::subtile_keys[subtile];
        const std::vector<std::string> &subs = res->tile().available_subtiles;
        if( std::find( subs.begin(), subs.end(), key ) != subs.end() ) {
            if( std::optional<tile_lookup_res> sub_res =
                    find_tile_looks_like( res->id() + "_" + key, category, "" ) ) {
                res = sub_res;
            }
        }
    }
    const tile_type &ttype = res->tile();
    out.multitile = was_multitile;
    out.subtile_scale = ttype.subtile_scale;
    out.vehicle_z_order = ttype.vehicle_z_order;
    out.fg_variant_count = static_cast<int>( ttype.fg.size() );
    out.bg_variant_count = static_cast<int>( ttype.bg.size() );
    out.offset = ttype.offset;
    out.resolved_id = &res->id();
    out.frozen_fallback = frozen_fallback || ( variant == "frozen" &&
                          res->id().find( "_var_frozen" ) == std::string::npos );
    const bool apply_frozen = out.frozen_fallback;
    const auto grade = [this, &mask, apply_frozen]( const int index ) {
        const texture *sprite = tileset_ptr->get_tile( index );
        if( mask && mask->active() && sprite ) {
            sprite = tileset_ptr->get_color_graded_tile( renderer, index, *mask, sprite );
        }
        if( apply_frozen && sprite ) {
            sprite = tileset_ptr->get_color_graded_tile( renderer, index,
                     frozen_color_grading_mask(), sprite );
        }
        return sprite;
    };

    int use_rota = rota < 0 ? 0 : rota;
    if( !force_rota && !ttype.rotates && category != TILE_CATEGORY::NONE &&
        category != TILE_CATEGORY::MONSTER ) {
        use_rota = 0;
    }
    unsigned int loc_rand = 0;
    if( ttype.fg.size() > 1 || ttype.bg.size() > 1 ) {
        loc_rand = sprite_variation::mix_seed( resolve_sprite_seed( res->id(), category, p ) );
        if( ttype.animated ) {
            has_animated_tiles_ = true;
            const auto now_ms = std::chrono::time_point_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() );
            int animation_frame = static_cast<int>( now_ms.time_since_epoch().count() / 17 ) + loc_rand;
            int frames_in_loop = ttype.fg.get_weight();
            if( frames_in_loop == 1 ) {
                frames_in_loop = ttype.bg.get_weight();
            }
            loc_rand = animation_frame % frames_in_loop;
        }
    }
    if( const std::vector<int> *fg = ttype.fg.pick( loc_rand ) ) {
        out.fg_count = static_cast<int>( fg->size() );
        if( !fg->empty() ) {
            if( fg->size() == 1 ) {
                out.fg_index = 0;
                out.rot4 = use_rota % 4;
            } else {
                out.fg_index = use_rota % static_cast<int>( fg->size() );
            }
            out.fg_sprite = ( *fg )[out.fg_index];
            out.fg = make_texture_draw_data_3d( grade( ( *fg )[out.fg_index] ), &out.fg_owner );
            out.fg_found = out.fg.has_value();
        }
    }
    if( const std::vector<int> *bg = ttype.bg.pick( loc_rand ) ) {
        out.bg_count = static_cast<int>( bg->size() );
        if( !bg->empty() ) {
            out.bg_index = bg->size() == 1 ? 0 : use_rota % static_cast<int>( bg->size() );
            out.bg_sprite = ( *bg )[out.bg_index];
            out.bg = make_texture_draw_data_3d( grade( ( *bg )[out.bg_index] ), &out.bg_owner );
            out.bg_found = out.bg.has_value();
        }
    }
    return out.fg_found || out.bg_found;
}

std::optional<texture_draw_data> cata_tiles::resolve_tinted_sprite_3d( const int sprite_index,
        const RGBColor &tint, std::shared_ptr<SDL_Texture> &owner )
{
    if( sprite_index < 0 || !tileset_ptr ) {
        return std::nullopt;
    }
    // Exactly the recolor draw_sprite_at applies for a painted vehicle part;
    // the tileset memoizes it per (source sprite, RGBA). 3D does its own
    // lighting, so the unmodified sprite is the source here.
    const texture *tinted = tileset_ptr->get_tinted_tile( renderer,
                            static_cast<size_t>( sprite_index ), tint, nullptr );
    if( !tinted ) {
        return std::nullopt;
    }
    return make_texture_draw_data_3d( tinted, &owner );
}

bool cata_tiles::find_overlay_looks_like_3d( bool male, const std::string &overlay,
        const std::string &variant, std::string &draw_id )
{
    return find_overlay_looks_like( male, overlay, variant, draw_id );
}

int cata_tiles::compute_occlusion_retract( const tripoint_bub_ms &pos, const int retract ) const
{
    if( retract >= 0 || ( !prevent_occlusion_transp && !prevent_occlusion_retract ) ) {
        return retract;
    }
    if( prevent_occlusion == 0 || disable_occlusion ) {
        return 0;
    }
    if( prevent_occlusion == 1 ) {
        return 100;
    }
    const point ref = is_isometric() ? o :
                      point( static_cast<int>( o.x + ( screentile_width / 2.0f ) ),
                             static_cast<int>( o.y - 1 + ( screentile_height / 2.0f ) ) );
    const point tgt = pos.raw().xy();
    const float dx = static_cast<float>( ref.x - tgt.x );
    const float dy = static_cast<float>( ref.y - tgt.y );
    const float dist_sq = dx * dx + dy * dy;
    const float d_min = prevent_occlusion_min_dist > 0.0 ? prevent_occlusion_min_dist :
                        tileset_ptr->get_prevent_occlusion_min_dist();
    const float d_max = prevent_occlusion_max_dist > 0.0 ? prevent_occlusion_max_dist :
                        tileset_ptr->get_prevent_occlusion_max_dist();
    if( d_min >= 0.0f && d_max > d_min ) {
        const float d_min_sq = d_min * d_min;
        const float d_max_sq = d_max * d_max;
        if( dist_sq <= d_min_sq ) {
            return 100;
        }
        if( dist_sq >= d_max_sq ) {
            return 0;
        }
        const float distance = std::sqrt( dist_sq );
        return static_cast<int>( 100.0 * ( 1.0 - std::clamp( ( distance - d_min ) /
                                           ( d_max - d_min ), 0.0f, 1.0f ) ) );
    }
    const float distance = std::sqrt( dist_sq );
    const float d_range = d_max - d_min;
    const float d_slope = d_range <= 0.0f ? 100.0 : 1.0 / d_range;
    return static_cast<int>( 100.0 * ( 1.0 - std::clamp( ( distance - d_min ) * d_slope, 0.0f,
                                       1.0f ) ) );
}

bool cata_tiles::try_draw_ascii_fallback( const std::string &id, const std::string &found_id,
        const TILE_CATEGORY category, const tripoint_bub_ms &pos, int subtile, int rota,
        const lit_level ll, const int retract, const bool nv_color_active, int &height_3d,
        const std::string &variant )
{
    bool is_linear = false;
    uint32_t sym = UNKNOWN_UNICODE;
    nc_color col = c_white;
    const season_type season = active_snapshot_ != nullptr ? active_snapshot_->header.season
                               : season_of_year( calendar::turn );
    lookup_ascii_symbol_for_category( id, found_id, category, subtile, rota, ll, variant,
                                      season, is_linear, sym, col );
    if( sym == 0 || sym >= 256 ) {
        return false;
    }
    const int pairNumber = col.to_color_pair_index();
    const cata_cursesport::pairs &colorpair = cata_cursesport::colorpairs[pairNumber];
    const int FG = colorpair.FG + ( col.is_bold() ? 8 : 0 );
    std::string generic_id = get_ascii_tile_id( sym, FG, -1 );
    if( !is_linear ) {
        rota = 0;
    }
    if( tileset_ptr->find_tile_type( generic_id ) ) {
        return draw_from_id_string_internal( generic_id, pos, subtile, rota, ll, retract,
                                             nv_color_active, height_3d );
    }
    generic_id = get_ascii_tile_id( sym, -1, -1 );
    if( tileset_ptr->find_tile_type( generic_id ) ) {
        return draw_from_id_string_internal( generic_id, pos, subtile, rota, ll, retract,
                                             nv_color_active, height_3d );
    }
    return false;
}

bool cata_tiles::draw_from_id_string_internal( const std::string &id, TILE_CATEGORY category,
        const std::string &subcategory, const tripoint_bub_ms &pos, int subtile, int rota,
        lit_level ll, int retract, bool apply_night_vision_goggles, int &height_3d,
        int intensity_level, const std::string &variant, const point &offset )
{
    restore_on_out_of_scope<bool> restore_decided( m_anchor_decided );
    restore_on_out_of_scope<std::optional<smooth_lighting::light_anchor>> restore_anchor(
                m_shown_anchor );
    if( !m_anchor_decided ) {
        m_anchor_decided = true;
        const bool filtered = smooth_lighting_active && !lit_per_tile;
        m_shown_anchor = filtered || test_draw_light_log != nullptr ?
                         default_light_anchor( category, id ) : std::nullopt;
    }
    const bool nv_color_active = apply_night_vision_goggles && get_option<bool>( "NV_GREEN_TOGGLE" );
    const point screen_pos = player_to_screen( pos.xy() );
    retract = compute_occlusion_retract( pos, retract );

    const tile_type *tt = nullptr;
    std::optional<tile_lookup_res> res;
    if( retract > 0 && prevent_occlusion_transp && category != TILE_CATEGORY::OVERMAP_VISION_LEVEL ) {
        res = find_tile_looks_like( id + "_transparent", category, variant );
        if( res ) {
            tt = &res->tile();
        }
    }
    if( intensity_level > 0 ) {
        res = find_tile_looks_like( id + "_int" + std::to_string( intensity_level ), category, variant );
        if( res ) {
            tt = &res->tile();
        }
    }
    if( !res ) {
        res = find_tile_looks_like( id, category, variant );
        if( res ) {
            tt = &res->tile();
        }
    }

    const std::string &found_id = res ? res->id() : id;
    const render25d::scoped_sprite_identity r25d_id( found_id, category, pos.z() );
    if( !tt ) {
        if( category == TILE_CATEGORY::TERRAIN ) {
            bool suppress_lower = false;
            if( m_cur_tile != nullptr &&
                std::holds_alternative<tile_render_info::sprite>( m_cur_tile->var ) ) {
                suppress_lower =
                    std::get<tile_render_info::sprite>( m_cur_tile->var ).dont_draw_lower_floor;
            }
            if( !suppress_lower ) {
                draw_zlevel_overlay( tripoint_bub_ms( pos ), ll, height_3d );
                if( id == "t_open_air" ) {
                    return true;
                }
            }
        }
        if( try_draw_ascii_fallback( id, found_id, category, pos, subtile, rota, ll, retract,
                                     nv_color_active, height_3d, variant ) ) {
            return true;
        }
    }
    return finish_draw_matched_tile( res, tt, found_id, category, subcategory, pos,
                                     screen_pos, subtile, rota, ll, retract, nv_color_active,
                                     height_3d, offset );
}

bool cata_tiles::finish_draw_matched_tile( const std::optional<tile_lookup_res> &res,
        const tile_type *tt, const std::string &found_id, const TILE_CATEGORY category,
        const std::string &subcategory, const tripoint_bub_ms &pos, const point &screen_pos,
        const int subtile, int rota, const lit_level ll, int retract, const bool nv_color_active,
        int &height_3d, const point &offset )
{
    const std::string &category_id = TILE_CATEGORY_IDS[static_cast<size_t>( category )];
    if( !tt && !category_id.empty() && !subcategory.empty() ) {
        tt = tileset_ptr->find_tile_type( "unknown_" + category_id + "_" + subcategory );
    }
    if( !tt && !category_id.empty() ) {
        tt = tileset_ptr->find_tile_type( "unknown_" + category_id );
    }
    if( !tt ) {
        tt = tileset_ptr->find_tile_type( "unknown" );
    }
    if( !tt ) {
        return false;
    }

    const std::string *sprite_id = &found_id;
    point render_offset = offset;
    if( subtile != -1 && tt->multitile ) {
        bool available = false;
        if( lookup_frame_ && res ) {
            const tile_lookup_frame::subtile_result child =
                lookup_frame_->find_subtile( *res, category, subtile );
            available = child.available;
            if( child.resolved ) {
                tt = &child.resolved->tile();
                sprite_id = &child.resolved->id();
                render_offset = point::zero;
                available = false;
            }
        } else {
            const auto &display_subtiles = tt->available_subtiles;
            available = std::find( display_subtiles.begin(), display_subtiles.end(),
                                   tile_lookup_frame::subtile_keys[subtile] ) != display_subtiles.end();
        }
        if( available ) {
            return draw_from_id_string_internal(
                       found_id + "_" + tile_lookup_frame::subtile_keys[subtile], category,
                       subcategory, pos, -1, rota, ll, retract, nv_color_active, height_3d, 0,
                       "", point() );
        }
    }

    const tile_type &display_tile = *tt;
    const bool has_choices = display_tile.fg.size() > 1 || display_tile.bg.size() > 1;
    const unsigned int seed = sprite_variation::capture_seed(
    { has_choices, category == TILE_CATEGORY::WEATHER }, [&]() {
        return resolve_sprite_seed( *sprite_id, category, pos );
    } );
    if( !display_tile.rotates && category != TILE_CATEGORY::NONE &&
        category != TILE_CATEGORY::MONSTER && category != TILE_CATEGORY::BULLET ) {
        rota = 0;
    }

    unsigned int loc_rand = 0;
    if( has_choices ) {
        loc_rand = sprite_variation::mix_seed( seed );
        if( display_tile.animated ) {
            has_animated_tiles_ = true;
            const auto now_ms = std::chrono::time_point_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() );
            int animation_frame = now_ms.time_since_epoch().count() / 17 + loc_rand;
            int frames_in_loop = display_tile.fg.get_weight();
            if( frames_in_loop == 1 ) {
                frames_in_loop = display_tile.bg.get_weight();
            }
            loc_rand = animation_frame % frames_in_loop;
        }
    }
    if( !prevent_occlusion_retract ) {
        retract = 0;
    }
    tile_render_params rp{ ll, nv_color_active, pos, m_draw_light, m_shown_anchor };
    test_draw_id = test_draw_light_log ? sprite_id : nullptr;
    if( category == TILE_CATEGORY::VEHICLE_PART ) {
        rp.tint = pending_part_tint_;
        render_offset += pending_part_offset_;
    }
    rp.color_grading = pending_color_grading_;
    rp.frozen_fallback = pending_frozen_fallback_;
    draw_tile_at( display_tile, screen_pos, loc_rand, rota, rp, retract, height_3d,
                  render_offset, category == TILE_CATEGORY::BULLET );
    return true;
}

unsigned int cata_tiles::resolve_sprite_seed( const std::string &found_id,
        TILE_CATEGORY category, const tripoint_bub_ms &pos ) const
{
    const auto abs_xy = [&]() -> point {
        if( active_snapshot_ != nullptr )
        {
            return active_snapshot_->header.abs_pos( pos ).raw().xy();
        }
        return pos.raw().xy();
    };
    switch( category ) {
        case TILE_CATEGORY::TERRAIN:
        case TILE_CATEGORY::FIELD:
        case TILE_CATEGORY::LIGHTING:
            return simple_point_hash( abs_xy() );
        case TILE_CATEGORY::VEHICLE_PART: {
            if( active_snapshot_ != nullptr ) {
                const auto &vp_ov = active_snapshot_->vpart_overrides();
                if( !vp_ov.empty() ) {
                    const auto vp_override = vp_ov.find( tripoint_bub_ms( pos ) );
                    if( vp_override != vp_ov.end() && std::get<0>( vp_override->second ) ) {
                        return simple_point_hash( std::get<4>( vp_override->second ).raw() );
                    }
                }
            }
            if( m_cur_tile != nullptr &&
                std::holds_alternative<tile_render_info::sprite>( m_cur_tile->var ) ) {
                const tile_render_info::sprite &cap =
                    std::get<tile_render_info::sprite>( m_cur_tile->var );
                if( cap.vpart_vehicle_id != 0 ) {
                    return simple_point_hash( cap.vpart_mount_pos.raw() );
                }
            }
            return 0;
        }
        case TILE_CATEGORY::FURNITURE: {
            const furn_str_id fid( found_id );
            if( fid.is_valid() && !fid.obj().is_movable() ) {
                return simple_point_hash( abs_xy() );
            }
            return 0;
        }
        case TILE_CATEGORY::OVERMAP_WEATHER:
        case TILE_CATEGORY::OVERMAP_TERRAIN:
        case TILE_CATEGORY::OVERMAP_VISION_LEVEL:
        case TILE_CATEGORY::MAP_EXTRA:
            return simple_point_hash( pos.raw().xy() );
        case TILE_CATEGORY::NONE:
            if( found_id == "graffiti" ) {
                if( active_snapshot_ != nullptr ) {
                    if( const render_tile_override_views *const ov =
                            active_snapshot_->find_override_views( pos );
                        ov != nullptr && ov->has_graffiti_override ) {
                        return std::hash<std::string> {}( ov->graffiti_text );
                    }
                }
                if( m_cur_tile != nullptr &&
                    std::holds_alternative<tile_render_info::sprite>( m_cur_tile->var ) ) {
                    return std::hash<std::string> {}(
                               std::get<tile_render_info::sprite>( m_cur_tile->var ).graffiti_content );
                }
                return 0;
            }
            if( string_starts_with( found_id, "graffiti" ) ) {
                return simple_point_hash( abs_xy() );
            }
            return 0;
        case TILE_CATEGORY::WEATHER: {
            static std::mt19937 weather_tile_rng( 0x5eed1236u );
            return static_cast<unsigned int>( weather_tile_rng() );
        }
        case TILE_CATEGORY::MONSTER:
            if( active_snapshot_ != nullptr &&
                active_snapshot_->monster_overrides().find( tripoint_bub_ms( pos ) ) ==
                active_snapshot_->monster_overrides().end() ) {
                if( const render_creature_entry *const crit = active_snapshot_->find_creature( pos ) ) {
                    return crit->sprite_seed;
                }
            }
            return 0;
        default:
            if( string_starts_with( found_id, "player_" ) && active_snapshot_ != nullptr ) {
                return active_snapshot_->header.player_name_hash;
            }
            if( string_starts_with( found_id, "npc_" ) && active_snapshot_ != nullptr ) {
                if( const render_creature_entry *const crit = active_snapshot_->find_creature( pos ) ) {
                    return static_cast<unsigned int>( crit->npc_id );
                }
            }
            return 0;
    }
}

#endif // TILES
