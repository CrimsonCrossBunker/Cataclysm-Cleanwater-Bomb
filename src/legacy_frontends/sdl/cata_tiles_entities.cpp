#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_render_view.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/mtype.h"
#include "domains/map/clzones.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/debug.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/render_world_snapshot_tiles.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/smooth_entities.h"
#include "legacy_frontends/sdl/tile_lookup.h"

namespace ccb::legacy_frontends::sdl_snapshot
{
point resolve_continuous_critter_offset( const render_world_snapshot &snap,
        const tripoint_bub_ms &p )
{
    const render_creature_entry *const crit = snap.find_creature( p );
    if( crit == nullptr ) {
        return point::zero;
    }
    if( crit->passenger_vehicle_id != 0 ) {
        if( const render_vehicle_entry *const veh = snap.find_vehicle( crit->passenger_vehicle_id ) ) {
            const point veh_off = smooth_vehicle_offset_px_exact(
                                      veh->stable_id, veh->prev_exact_x, veh->prev_exact_y,
                                      veh->exact_x, veh->exact_y, veh->abs_pos.z(),
                                      veh->is_player_vehicle );
            const bool veh_moved = std::abs( veh->exact_x - veh->prev_exact_x ) > 1e-6 ||
                                   std::abs( veh->exact_y - veh->prev_exact_y ) > 1e-6;
            if( veh_moved || veh_off != point::zero ) {
                smooth_creature_snap_to( static_cast<std::uintptr_t>( crit->stable_id ),
                                         crit->abs_pos );
                return veh_off;
            }
        }
    }
    return smooth_creature_offset_px_snapshot(
               crit->stable_id, crit->prev_abs_pos, crit->abs_pos, crit->is_avatar );
}
} // namespace ccb::legacy_frontends::sdl_snapshot

std::optional<creature_render_view> cata_tiles::capture_critter_view(
    const tripoint_bub_ms &p, bool invisible ) const
{
    if( active_snapshot_ != nullptr ) {
        const auto &mon_ov = active_snapshot_->monster_overrides();
        const auto override = mon_ov.find( p );
        if( override != mon_ov.end() ) {
            const mtype_id id = std::get<0>( override->second );
            if( !id ) {
                return std::nullopt;
            }
            creature_render_view view;
            view.overridden = true;
            view.body = id.str();
            view.species = id->species.empty() ? empty_string : id->species.begin()->str();
            view.rotation = 0;
            view.disposition = "overlay_" + Creature::attitude_raw_string( std::get<3>( override->second ) );
            return view;
        }
        if( const render_creature_entry *const crit = active_snapshot_->find_creature( p ) ) {
            return invisible ? crit->invisible_view : crit->visible_view;
        }
    }
    return std::nullopt;
}

void cata_tiles::compute_active_critter_offset( const render_world_snapshot &snap,
        const tripoint_bub_ms &p, point &off )
{
    const tripoint_abs_ms abs = snap.header.abs_pos( p );
    const auto move_it = m_creature_anims.find( abs );
    const auto hit_it = m_creature_hit_anims.find( abs );
    const auto atk_it = m_creature_attack_anims.find( abs );
    const bool has_move = move_it != m_creature_anims.end();
    const bool has_hit = hit_it != m_creature_hit_anims.end();
    const bool has_atk = atk_it != m_creature_attack_anims.end();
    if( !has_move && !has_hit && !has_atk ) {
        return;
    }
    has_animated_tiles_ = true;
    const point screen_here = player_to_screen( p.xy() );
    const auto tile_dir_to_px = [&]( const point & d ) -> point {
        return player_to_screen( p.xy() + point_rel_ms( d.x, d.y ) ) - screen_here;
    };
    if( has_move ) {
        const creature_move_anim &anim = move_it->second;
        const float back = 1.0f - move_anim_eased( anim.curve, anim.progress );
        const point raw_delta = tile_dir_to_px( anim.delta_tiles );
        off.x += static_cast<int>( raw_delta.x * back );
        off.y += static_cast<int>( raw_delta.y * back );
        const float h = move_anim_hop( anim.curve, anim.progress );
        if( h != 0.0f ) {
            off.y -= static_cast<int>( h * ( tile_height * 0.5f ) );
        }
    }
    if( has_hit ) {
        const creature_hit_anim &anim = hit_it->second;
        if( anim.dir_tiles.x != 0 || anim.dir_tiles.y != 0 ) {
            const float k = lunge_out_and_back( anim.progress ) * anim.magnitude_tiles;
            const point dir_px = tile_dir_to_px( anim.dir_tiles );
            off.x += static_cast<int>( dir_px.x * k );
            off.y += static_cast<int>( dir_px.y * k );
        } else {
            const float b = hit_anim_bounce( anim.progress );
            off.y -= static_cast<int>( b * ( tile_height * anim.magnitude_tiles ) );
        }
    }
    if( has_atk ) {
        const creature_attack_anim &anim = atk_it->second;
        const float l = lunge_out_and_back( anim.progress ) * anim.dist_tiles;
        const point dir_px = tile_dir_to_px( anim.dir_tiles );
        off.x += static_cast<int>( dir_px.x * l );
        off.y += static_cast<int>( dir_px.y * l );
    }
}

bool cata_tiles::apply_critter_animation_offset( const render_world_snapshot &snap,
        const tripoint_bub_ms &p, const lit_level ll, const int height_3d,
        const std::array<bool, 5> &invisible, point &off, bool &deferred )
{
    deferred = false;
    if( snap.monster_overrides().empty() && smooth_entities_enabled() ) {
        off += ccb::legacy_frontends::sdl_snapshot::resolve_continuous_critter_offset( snap, p );
    }
    if( !m_creature_anims.empty() || !m_creature_hit_anims.empty() ||
        !m_creature_attack_anims.empty() ) {
        const tripoint_abs_ms abs = snap.header.abs_pos( p );
        if( m_creature_anims.find( abs ) != m_creature_anims.end() ||
            m_creature_hit_anims.find( abs ) != m_creature_hit_anims.end() ||
            m_creature_attack_anims.find( abs ) != m_creature_attack_anims.end() ) {
            compute_active_critter_offset( snap, p, off );
        }
    }
    if( off == point::zero ) {
        return false;
    }
    if( m_collecting_glide_critters && off.y > 0 ) {
        m_deferred_glide_critters.push_back( { p, ll, height_3d, invisible } );
        deferred = true;
        return false;
    }
    m_entity_draw_offset = off;
    return true;
}

bool cata_tiles::draw_critter_at( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                  const std::array<bool, 5> &invisible )
{
    const render_world_snapshot &snap = *active_snapshot_;
    if( snap.monster_overrides().empty() &&
        snap.creature_positions.find( p ) == snap.creature_positions.end() ) {
        return false;
    }

    restore_on_out_of_scope restore_entity_offset( m_entity_draw_offset );
    point off;
    if( defer_or_offset_subtile_critter( snap, p, ll, height_3d, invisible, off ) ) {
        return false;
    }
    bool deferred = false;
    apply_critter_animation_offset( snap, p, ll, height_3d, invisible, off, deferred );
    if( deferred ) {
        return false;
    }

    const std::optional<creature_render_view> captured = capture_critter_view( p, invisible[0] );
    if( !captured ) {
        return false;
    }
    const creature_render_view &view = *captured;
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    if( view.overridden || view.special ) {
        m_draw_light = draw_light::fixed;
    }
    if( view.special ) {
        return draw_from_id_string( view.body, TILE_CATEGORY::NONE, empty_string, p, 0, 0,
                                    lit_level::LIT, false, height_3d );
    }
    bool result = false;
    bool frozen_fallback = false;
    if( view.rider ) {
        int rider_height = 6;
        draw_entity_view( *view.rider, p, ll, rider_height );
    }
    if( !view.body.empty() && view.rotation >= -1 ) {
        const std::string &id = !view.ridden_body.empty() &&
                                tileset_ptr->find_tile_type( view.ridden_body ) ?
                                view.ridden_body : view.body;
        restore_on_out_of_scope restore_mask( pending_color_grading_ );
        restore_on_out_of_scope restore_frozen( pending_frozen_fallback_ );
        pending_color_grading_ = view.color_grading;
        const std::optional<tile_lookup_res> resolved =
            find_tile_looks_like( id, TILE_CATEGORY::MONSTER, view.variant );
        frozen_fallback = view.variant == "frozen" &&
                          ( !resolved || resolved->id().find( "_var_frozen" ) == std::string::npos );
        pending_frozen_fallback_ = frozen_fallback;
        result = draw_from_id_string( id, TILE_CATEGORY::MONSTER, view.species, p, corner,
                                      view.rotation, view.overridden ? lit_level::LIT : ll,
                                      false, height_3d, 0, view.variant );
    }
    if( view.character ) {
        draw_entity_view( *view.character, p, ll, height_3d );
        result = view.character_result;
    }
    if( view.monster_overlays ) {
        restore_on_out_of_scope restore_frozen( pending_frozen_fallback_ );
        pending_frozen_fallback_ = frozen_fallback;
        draw_entity_view( *view.monster_overlays, p, ll, height_3d );
    }
    if( result && !view.disposition.empty() && show_creature_overlay_icons ) {
        restore_on_out_of_scope bounds( m_cur_bounds );
        restore_on_out_of_scope tint( m_cur_tint_sprites );
        m_cur_bounds = nullptr;
        m_cur_tint_sprites = nullptr;
        if( tileset_ptr->find_tile_type( view.disposition ) ) {
            draw_from_id_string( view.disposition, TILE_CATEGORY::NONE, empty_string, p, 0, 0,
                                 lit_level::LIT, false, height_3d );
        }
    }
    return result;
}

bool cata_tiles::draw_critter_above( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                     const std::array<bool, 5> &invisible )
{
    if( invisible[0] || active_snapshot_ == nullptr ) {
        return false;
    }
    const render_above_shadow *const shadow = active_snapshot_->find_above_shadow( p );
    if( shadow == nullptr || !shadow->has_shadow ) {
        return false;
    }

    sprite_screen_bounds *saved_bounds = m_cur_bounds;
    auto *saved_tint = m_cur_tint_sprites;
    const tile_tint *saved_tile_tint = m_cur_tint;
    m_cur_bounds = nullptr;
    m_cur_tint_sprites = nullptr;
    m_cur_tint = nullptr;
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    m_draw_light = draw_light::fixed;

    bool drew = false;
    if( draw_from_id_string( "shadow", TILE_CATEGORY::NONE, empty_string, p,
                             0, 0, ll, false, height_3d ) &&
        !shadow->disposition.empty() ) {
        const std::string &disposition = shadow->disposition;
        if( tileset_ptr->find_tile_type( disposition ) ) {
            draw_from_id_string( disposition, TILE_CATEGORY::NONE, empty_string, p, 0, 0,
                                 lit_level::LIT, false, height_3d );
        }
        drew = true;
    }
    m_cur_bounds = saved_bounds;
    m_cur_tint_sprites = saved_tint;
    m_cur_tint = saved_tile_tint;
    return drew;
}

bool cata_tiles::draw_zone_mark( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                 const std::array<bool, 5> &invisible )
{
    if( invisible[0] || active_snapshot_ == nullptr ||
        !active_snapshot_->header.zones_manager_open ) {
        return false;
    }
    const render_dynamic_tile_extras *const extras = active_snapshot_->find_dynamic_extras( p );
    if( extras != nullptr && !extras->zone_mark.empty() ) {
        restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
        m_draw_light = draw_light::fixed;
        return draw_from_id_string( extras->zone_mark, TILE_CATEGORY::NONE, empty_string, p,
                                    0, 0, ll, nv_goggles_activated, height_3d );
    }
    return false;
}

bool cata_tiles::draw_zombie_revival_indicators( const tripoint_bub_ms &pos, const lit_level /*ll*/,
        int &height_3d, const std::array<bool, 5> &invisible )
{
    if( invisible[0] ||
        ( active_snapshot_ != nullptr &&
          active_snapshot_->item_overrides().find( pos ) != active_snapshot_->item_overrides().end() ) ) {
        return false;
    }
    const tile_render_info::sprite &cap =
        std::get<tile_render_info::sprite>( m_cur_tile->var );
    if( !cap.has_revivable_corpse ) {
        return false;
    }
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    m_draw_light = draw_light::fixed;
    return draw_from_id_string( ZOMBIE_REVIVAL_INDICATOR, TILE_CATEGORY::NONE,
                                empty_string, pos, 0, 0, lit_level::LIT, false, height_3d );
}

void cata_tiles::flush_sprite_shader_for_untextured_draw()
{
    if( !unbind_sprite_shader() ) {
        throw std::runtime_error(
            "cata_tiles::flush_sprite_shader_for_untextured_draw: variant_pass flush failed; renderer in undefined state" );
    }
}

void cata_tiles::draw_zlevel_overlay( const tripoint_bub_ms &p, const lit_level ll, int &height_3d )
{
    flush_sprite_shader_for_untextured_draw();
    const point screen = player_to_screen( p.xy() );
    SDL_Rect draw_rect;
    if( is_isometric() ) {
        draw_rect.x = screen.x;
        draw_rect.y = screen.y + tile_height - tile_width * 3 / 8 - height_3d;
        draw_rect.w = tile_width;
        draw_rect.h = tile_width / 4;
    } else {
        draw_rect.x = screen.x;
        draw_rect.y = screen.y - height_3d;
        draw_rect.w = tile_width;
        draw_rect.h = tile_height;
    }
    SDL_Color fog_color = curses_color_to_SDL( c_black );
    if( ll == lit_level::BRIGHT_ONLY || ll == lit_level::BRIGHT || ll == lit_level::LIT ) {
        fog_color = curses_color_to_SDL( c_light_gray );
    } else if( ll == lit_level::LOW ) {
        fog_color = curses_color_to_SDL( c_dark_gray );
    }
    fog_color.a = fog_alpha;
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    geometry->rect( renderer, draw_rect, fog_color );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
}

namespace
{

std::vector<std::string> get_state_sprite_suffixes( const character_state_snapshot &snap )
{
    std::vector<std::string> suffixes;
    if( snap.downed ) {
        suffixes.emplace_back( "_downed" );
    }
    if( snap.lying_down ) {
        suffixes.emplace_back( "_lying" );
    }
    if( !snap.movement_mode.empty() && snap.movement_mode != "walk" ) {
        suffixes.emplace_back( "_" + snap.movement_mode );
    }
    if( !snap.activity.empty() && snap.activity != "none" ) {
        suffixes.emplace_back( "_" + snap.activity );
    }
    if( !snap.body_size.empty() && snap.body_size != "medium" ) {
        suffixes.emplace_back( "_" + snap.body_size );
    }
    return suffixes;
}

std::optional<std::string> find_state_override_tile_id(
    const tileset &ts, const std::string &base_id,
    const std::string &resolved_id, const std::vector<std::string> &suffixes )
{
    for( const std::string &suffix : suffixes ) {
        std::string candidate = base_id + suffix;
        if( ts.find_tile_type( candidate ) != nullptr ) {
            return candidate;
        }
        if( resolved_id != base_id ) {
            std::string fallback = resolved_id + suffix;
            if( ts.find_tile_type( fallback ) != nullptr ) {
                return fallback;
            }
        }
    }
    return std::nullopt;
}

const active_uv_warp *resolve_entity_uv_warp(
    const tileset &ts, const character_state_snapshot &snap,
    const std::vector<bool> &signature, active_uv_warp &out_warp )
{
    const warp_surface_entry *entry = ts.get_or_build_warp_composite( snap, signature );
    if( entry == nullptr || !entry->surface ) {
        return nullptr;
    }
    out_warp = active_uv_warp{ &entry->surface, entry->offset, entry->offset_mode, entry->hash };
    return &out_warp;
}

} // namespace

void cata_tiles::draw_entity_view( const entity_render_view &view, const tripoint_bub_ms &p,
                                   lit_level ll, int &height_3d )
{
    const int base_height = height_3d;
    restore_on_out_of_scope restore_mask( pending_color_grading_ );
    restore_on_out_of_scope restore_frozen( pending_frozen_fallback_ );
    restore_on_out_of_scope restore_warp( active_uv_warp_ );
    const bool frozen_fallback = pending_frozen_fallback_;
    pending_color_grading_ = view.color_grading;

    const auto &state_modifiers = tileset_ptr->get_state_modifiers();
    const bool state_enabled = use_state_modifiers && view.state_modifiers.has_value();
    const bool apply_warps = state_enabled && !state_modifiers.empty();
    const std::vector<std::string> state_suffixes = state_enabled ?
            get_state_sprite_suffixes( *view.state_modifiers ) : std::vector<std::string> {};

    if( !view.body.empty() ) {
        const auto category = to_TILE_CATEGORY.find( view.category );
        if( category == to_TILE_CATEGORY.end() ) {
            debugmsg( "invalid tile category %s", view.category );
        }
        const std::optional<std::string> body_override =
            state_suffixes.empty() ? std::nullopt :
            find_state_override_tile_id( *tileset_ptr, view.body, view.body, state_suffixes );
        active_uv_warp base_warp;
        active_uv_warp_ = nullptr;
        if( !body_override && apply_warps ) {
            std::vector<bool> base_sig( state_modifiers.size(), false );
            for( size_t i = 0; i < state_modifiers.size(); ++i ) {
                base_sig[i] = state_modifiers[i].whitelist.empty();
            }
            active_uv_warp_ = resolve_entity_uv_warp(
                                  *tileset_ptr, *view.state_modifiers, base_sig, base_warp );
        }
        if( view.rotation >= -1 ) {
            draw_from_id_string( body_override.value_or( view.body ),
                                 category == to_TILE_CATEGORY.end() ? TILE_CATEGORY::NONE :
                                 category->second, empty_string, p, corner, view.rotation, ll,
                                 false, height_3d );
        }
    }
    const auto &global_whitelist = tileset_ptr->get_global_warp_whitelist();
    const auto &global_blacklist = tileset_ptr->get_global_warp_blacklist();
    for( size_t i = 0; i < view.overlays.size(); ++i ) {
        const auto &overlay = view.overlays[i];
        const bool icon = is_creature_overlay_icon( overlay.first );
        pending_color_grading_ = icon ? std::nullopt :
                                 i < view.overlay_masks.size() && view.overlay_masks[i] ?
                                 view.overlay_masks[i] : view.color_grading;
        pending_frozen_fallback_ = !icon && frozen_fallback;
        std::string id = overlay.first;
        if( !find_overlay_looks_like( view.male, overlay.first, overlay.second, id ) ) {
            continue;
        }
        const std::optional<std::string> overlay_override =
            ( !icon && !state_suffixes.empty() ) ?
            find_state_override_tile_id( *tileset_ptr, overlay.first, id, state_suffixes ) :
            std::nullopt;
        active_uv_warp overlay_warp;
        active_uv_warp_ = nullptr;
        if( !icon && !overlay_override && apply_warps ) {
            std::vector<bool> overlay_sig( state_modifiers.size(), false );
            for( size_t g = 0; g < state_modifiers.size(); ++g ) {
                overlay_sig[g] = group_applies_to_overlay(
                                     state_modifiers[g], overlay.first, global_whitelist, global_blacklist );
            }
            active_uv_warp_ = resolve_entity_uv_warp(
                                  *tileset_ptr, *view.state_modifiers, overlay_sig, overlay_warp );
        }
        int overlay_height = view.stack_overlays ? height_3d : base_height;
        if( view.rotation >= -1 ) {
            draw_from_id_string( overlay_override.value_or( id ), TILE_CATEGORY::NONE,
                                 empty_string, p, corner, view.rotation, ll, false,
                                 overlay_height );
        }
        height_3d = std::max( height_3d, overlay_height );
    }
}

void cata_tiles::draw_entity_with_overlays( const Character &ch, const tripoint_bub_ms &p,
        lit_level ll, int &height_3d, const FacingDirection facing_override )
{
    draw_entity_view( capture_character_render_view( ch, facing_override ), p, ll, height_3d );
}

void cata_tiles::draw_entity_with_overlays( const monster &mon, const tripoint_bub_ms &p,
        lit_level ll, int &height_3d )
{
    draw_entity_view( capture_monster_overlay_view( mon ), p, ll, height_3d );
}

bool cata_tiles::draw_item_highlight( const tripoint_bub_ms &pos, int &height_3d )
{
    restore_on_out_of_scope restore_mask( pending_color_grading_ );
    restore_on_out_of_scope restore_frozen( pending_frozen_fallback_ );
    pending_color_grading_.reset();
    pending_frozen_fallback_ = false;
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    m_draw_light = draw_light::fixed;
    return draw_from_id_string( ITEM_HIGHLIGHT, TILE_CATEGORY::NONE, empty_string, pos, 0, 0,
                                lit_level::LIT, false, height_3d );
}

#endif // TILES
