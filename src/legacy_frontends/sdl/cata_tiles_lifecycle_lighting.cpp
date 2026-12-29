#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "avatar.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/overlay_ordering.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/frame_profiler.h"
#include "legacy_frontends/sdl/pixel_minimap.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/smooth_camera.h"
#include "legacy_frontends/sdl/smooth_entities.h"
#include "legacy_frontends/sdl/tileset_loader.h"
#include "legacy_frontends/uistate.h"
#include "sim/session/sim_ui_marshal_port.h"

void tileset::clear()
{
    tile_values.clear();
    shadow_tile_values.clear();
    night_tile_values.clear();
    overexposed_tile_values.clear();
    memory_tile_values.clear();
    silhouette_tile_values.clear();
    tinted_tile_values.clear();
    state_modifiers.clear();
    global_warp_whitelist.clear();
    global_warp_blacklist.clear();
    modifier_sprite_surfaces.clear();
    warped_tile_values.clear();
    warp_surface_cache.clear();
    atlas_descriptors.clear();
    default_item_highlight_index.reset();
    renderer_instance_generation_at_upload = 0;
    gpu_textures_generation_at_upload = 0;
    duplicate_ids.clear();
    tile_ids.clear();
    for( std::unordered_map<std::string, season_tile_value> &m : tile_ids_by_season ) {
        m.clear();
    }
    item_layer_data.clear();
    field_layer_data.clear();
    clear_vehicle_caches();
}

uint64_t compute_tileset_filter_fingerprint( const std::string &memory_map_mode )
{
    auto mix = []( uint64_t &h, uint64_t v ) {
        h ^= v + 0x9e3779b97f4a7c15ULL + ( h << 6 ) + ( h >> 2 );
    };
    uint64_t h = 0;
    mix( h, std::hash<std::string> {}( get_option<std::string>( "SCALING_MODE" ) ) );
    if( memory_map_mode == "color_pixel_custom" ) {
        mix( h, static_cast<uint64_t>( get_option<int>( "MEMORY_RGB_DARK_RED" ) ) );
        mix( h, static_cast<uint64_t>( get_option<int>( "MEMORY_RGB_DARK_GREEN" ) ) );
        mix( h, static_cast<uint64_t>( get_option<int>( "MEMORY_RGB_DARK_BLUE" ) ) );
        mix( h, static_cast<uint64_t>( get_option<int>( "MEMORY_RGB_BRIGHT_RED" ) ) );
        mix( h, static_cast<uint64_t>( get_option<int>( "MEMORY_RGB_BRIGHT_GREEN" ) ) );
        mix( h, static_cast<uint64_t>( get_option<int>( "MEMORY_RGB_BRIGHT_BLUE" ) ) );
        const float gamma = get_option<float>( "MEMORY_GAMMA" );
        uint32_t gamma_bits = 0;
        std::memcpy( &gamma_bits, &gamma, sizeof( gamma_bits ) );
        mix( h, static_cast<uint64_t>( gamma_bits ) );
    }
    return h;
}

const tile_type *tileset::find_tile_type( const std::string &id ) const
{
    const auto iter = tile_ids.find( id );
    return iter != tile_ids.end() ? &iter->second : nullptr;
}

std::optional<tile_lookup_res>
tileset::find_tile_type_by_season( const std::string &id, season_type season ) const
{
    cata_assert( season < season_type::NUM_SEASONS );
    const auto iter = tile_ids_by_season[season].find( id );
    if( iter == tile_ids_by_season[season].end() ) {
        return std::nullopt;
    }
    const tileset::season_tile_value &res = iter->second;
    if( res.season_tile ) {
        return res.season_tile;
    } else if( res.default_tile ) {
        return tile_lookup_res( iter->first, *res.default_tile );
    }
    debugmsg( "empty record found in `tile_ids_by_season` for key: %s", id );
    return std::nullopt;
}

tile_type &tileset::create_tile_type( const std::string &id, tile_type &&new_tile_type )
{
    tile_ids[id] = std::move( new_tile_type );
    auto inserted = tile_ids.find( id );
    const std::string &inserted_id = inserted->first;
    tile_type &inserted_tile = inserted->second;

    constexpr size_t suffix_len = 15;
    // NOLINTNEXTLINE(cata-use-mdarray,modernize-avoid-c-arrays)
    constexpr char season_suffix[NUM_SEASONS][suffix_len] = {
        "_season_spring", "_season_summer", "_season_autumn", "_season_winter"
    };
    bool has_season_suffix = false;
    for( int i = 0; i < NUM_SEASONS; i++ ) {
        if( string_ends_with( id, season_suffix[i] ) ) {
            has_season_suffix = true;
            season_tile_value &value = tile_ids_by_season[i][id.substr( 0,
                                       id.size() - strlen( season_suffix[i] ) )];
            value.season_tile = tile_lookup_res( inserted_id, inserted_tile );
            break;
        }
    }
    if( !has_season_suffix ) {
        for( auto &by_season_map : tile_ids_by_season ) {
            by_season_map[id].default_tile = &inserted_tile;
        }
    }
    return inserted_tile;
}

bool service_mode2_upload_interrupt( const atlas_upload_interrupt interrupt,
                                     atlas_replay_quarantine &quarantine,
                                     const uint64_t instance_before )
{
    if( interrupt == atlas_upload_interrupt::renderer_invalidated ) {
        quarantine.abandon_pre_lost_renderer();
    } else if( interrupt == atlas_upload_interrupt::shader_boundary_lost ) {
        quarantine.abandon_pre_lost_renderer();
        renderer_coordinator.request_recovery( renderer_recovery_severity::device_lost );
    } else if( interrupt == atlas_upload_interrupt::paused ) {
        pump_until_renderer_foreground();
    }
    drain_renderer_recovery();
    const bool recovered = renderer_coordinator.state() == renderer_recovery_state::ready;
    if( !quarantine.empty() ) {
        if( recovered && renderer_coordinator.instance_generation() == instance_before ) {
            quarantine.drain_live_renderer();
        } else {
            quarantine.abandon_pre_lost_renderer();
        }
    }
    return recovered;
}

void cata_tiles::load_tileset( const std::string &tileset_id, const bool precheck,
                               const bool force, const bool pump_events, const bool terrain )
{
    renderer_texture_generations gens = renderer_coordinator.texture_generations();
    const uint64_t current_platform_sprite_sheet_generation = platform_sprite_sheet_generation();
    const bool platform_sprite_sheets_changed =
        platform_sprite_sheet_generation_at_load != current_platform_sprite_sheet_generation;
    if( tileset_ptr && tileset_ptr->get_tileset_id() == tileset_id && !force
        && tileset_ptr->get_renderer_instance_generation_at_upload() == gens.instance
        && tileset_ptr->get_gpu_textures_generation_at_upload() == gens.textures
        && !platform_sprite_sheets_changed
        && tileset_ptr->get_memory_map_mode_at_upload() == memory_map_mode
        && tileset_ptr->get_filter_fingerprint_at_upload()
        == compute_tileset_filter_fingerprint( memory_map_mode ) ) {
        return;
    }
    const std::map<std::string, int> overlay_ordering_snapshot = tileset_mutation_overlay_ordering;
    tileset_mutation_overlay_ordering.clear();

    atlas_replay_quarantine quarantine;
    const atlas_upload_poll poll = []() {
        return renderer_coordinator.mode2_upload_poll();
    };
    bool published = false;
    while( true ) {
        atlas_upload_interrupt interrupt = atlas_upload_interrupt::none;
        std::shared_ptr<const tileset> loaded;
        const uint64_t instance_before = gens.instance;
        {
            atlas_upload_scope upload_guard( !precheck );
            loaded = cache.load_tileset( tileset_id, renderer, precheck,
                                         force || platform_sprite_sheets_changed, pump_events, terrain,
                                         memory_map_mode, gens.instance, gens.textures,
                                         precheck ? atlas_upload_poll{} : poll,
                                         precheck ? nullptr : &quarantine, &interrupt );
        }
        if( interrupt == atlas_upload_interrupt::none ) {
            store_tileset_ptr( loaded );
            platform_sprite_sheet_generation_at_load = current_platform_sprite_sheet_generation;
            published = true;
            break;
        }
        if( !service_mode2_upload_interrupt( interrupt, quarantine, instance_before ) ) {
            break;
        }
        gens = renderer_coordinator.texture_generations();
    }

    if( !published ) {
        tileset_mutation_overlay_ordering = overlay_ordering_snapshot;
    }
    set_draw_scale( 16 );
    fog_alpha = is_isometric() ? std::min( std::max( int( 255.0f - 255.0f * pow( 155.0f / 255.0f,
                                           zlevel_height / 100.0f ) ), 40 ), 150 ) : 100;

    if( !precheck && published ) {
        drain_renderer_recovery();
    }
}

void cata_tiles::reinit()
{
    set_draw_scale( 16 );
    void_explosion_light();
    clear_screen_shake();
    reset_smooth_terrain_camera();
    reset_smooth_entities();
    reset_smooth_overmap_camera();
    void_bullet_anim();
    if( snapshot_producer_ ) {
        snapshot_producer_->reset();
    }
    active_snapshot_ = nullptr;
    display_buffer_draw_scope draw_scope;
    if( !draw_scope.should_draw() ) {
        return;
    }
    RenderClear( renderer );
}

const texture *cata_tiles::ui_sprite( const std::string &id ) const
{
    if( !tileset_ptr ) {
        return nullptr;
    }
    const tile_type *tile = tileset_ptr->find_tile_type( id );
    if( tile == nullptr ) {
        return nullptr;
    }
    const std::vector<int> *sprites = tile->fg.pick( 0 );
    if( sprites == nullptr || sprites->empty() ) {
        sprites = tile->bg.pick( 0 );
    }
    return sprites == nullptr || sprites->empty() ? nullptr :
           tileset_ptr->get_tile( static_cast<std::size_t>( sprites->front() ) );
}

void cata_tiles::set_draw_scale( int scale )
{
    cata_assert( tileset_ptr );
    if( scale <= 0 ) {
        debugmsg( "Invalid tileset draw scale %d, using default %d", scale, DEFAULT_TILESET_ZOOM );
        scale = DEFAULT_TILESET_ZOOM;
    }
    current_draw_scale_ = scale;
    const int mult = tileset_ptr->get_tile_pixelscale() * scale;
    const int div = 16;
    tile_width = tileset_ptr->get_tile_width() * mult / div;
    tile_height = tileset_ptr->get_tile_height() * mult / div;
    max_tile_extent = tileset_ptr->get_max_tile_extent();
    max_tile_extent.p_min.x = divide_round_down( max_tile_extent.p_min.x * mult, div );
    max_tile_extent.p_min.y = divide_round_down( max_tile_extent.p_min.y * mult, div );
    max_tile_extent.p_max.x = divide_round_down( max_tile_extent.p_max.x * mult, div );
    max_tile_extent.p_max.y = divide_round_down( max_tile_extent.p_max.y * mult, div );
    zlevel_height = tileset_ptr->get_zlevel_height();
}

void cata_tiles::set_draw_scale_exact( double scale )
{
    if( !tileset_ptr ) {
        return;
    }
    scale = std::max( 1.0, scale );
    const double mult = static_cast<double>( tileset_ptr->get_tile_pixelscale() ) * scale;
    const double div = 16.0;
    tile_width = std::max( 1, static_cast<int>( std::lround(
                               static_cast<double>( tileset_ptr->get_tile_width() ) * mult / div ) ) );
    tile_height = std::max( 1, static_cast<int>( std::lround(
                                static_cast<double>( tileset_ptr->get_tile_height() ) * mult / div ) ) );
    max_tile_extent = tileset_ptr->get_max_tile_extent();
    max_tile_extent.p_min.x = static_cast<int>( std::floor( max_tile_extent.p_min.x * mult / div ) );
    max_tile_extent.p_min.y = static_cast<int>( std::floor( max_tile_extent.p_min.y * mult / div ) );
    max_tile_extent.p_max.x = static_cast<int>( std::ceil( max_tile_extent.p_max.x * mult / div ) );
    max_tile_extent.p_max.y = static_cast<int>( std::ceil( max_tile_extent.p_max.y * mult / div ) );
    zlevel_height = tileset_ptr->get_zlevel_height();
}

void cata_tiles::set_draw_cache_dirty()
{
    external_draw_cache_dirty_.store( true, std::memory_order_release );
}

void cata_tiles::draw_minimap( const point &dest, const tripoint_bub_ms &center, int width,
                               int height, const bool force_scale_to_fit )
{
    minimap->set_type( is_isometric() ? pixel_minimap_type::iso : pixel_minimap_type::ortho );
    if( const std::shared_ptr<const ccb::session::RenderMinimapSnapshot> mm =
            latest_minimap_snapshot(); mm && mm->center == center ) {
        minimap->draw_from_snapshot( SDL_Rect{ dest.x, dest.y, width, height }, *mm,
                                     force_scale_to_fit );
        return;
    }
    minimap->draw( SDL_Rect{ dest.x, dest.y, width, height }, center, force_scale_to_fit );
}

bool cata_tiles::draw_minimap_from_latest_snapshot( const point &dest, int width, int height,
        const bool force_scale_to_fit )
{
    const std::shared_ptr<const ccb::session::RenderMinimapSnapshot> mm =
        latest_minimap_snapshot();
    if( !mm ) {
        return false;
    }
    minimap->set_type( is_isometric() ? pixel_minimap_type::iso : pixel_minimap_type::ortho );
    minimap->draw_from_snapshot( SDL_Rect{ dest.x, dest.y, width, height }, *mm,
                                 force_scale_to_fit );
    return true;
}

bool cata_tiles::has_blinking_minimap() const
{
    return minimap->has_blinking_beacons();
}

void cata_tiles::reset_minimap()
{
    minimap->reset();
}

void cata_tiles::reset_character_preview()
{
    char_preview_work_tex.reset();
    char_preview_tex.reset();
    char_preview_work_w = 0;
    char_preview_work_h = 0;
    char_preview_w = 0;
    char_preview_h = 0;
}

void cata_tiles::reset_tint_mask()
{
    tint_mask_tex.reset();
    tint_mask_w = 0;
    tint_mask_h = 0;
}

std::optional<smooth_lighting::lit_failure> smooth_lightmap::ensure_texture(
    const SDL_Renderer_Ptr &renderer )
{
    if( !texture_ ) {
        texture_ = CreateTexture( renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                  smooth_lighting::lightmap_width, smooth_lighting::lightmap_height );
        keys_.forget_all();
        uploaded_ = {};
    }
    if( !texture_ ) {
        return smooth_lighting::lit_failure::texture_create;
    }
    return std::nullopt;
}

void smooth_lightmap::reset()
{
    texture_.reset();
    keys_.forget_all();
    uploaded_ = {};
    extent_ = {};
    failures_.reset();
}

bool smooth_lightmap::needs_fill_snapshot( const render_world_snapshot &snap,
        const smooth_lighting::lightmap_fill_settings &settings,
        const int min_z, const int max_z ) const
{
    if( !texture_ || !keys_.covers_settings( settings ) ) {
        return true;
    }
    for( int z = min_z; z <= max_z; ++z ) {
        if( !snap.draw_points_cache.is_z_populated( z ) ) {
            continue;
        }
        if( keys_.needs_fill( z, snap.light_layer( z ).inputs ) ) {
            return true;
        }
    }
    return false;
}

void smooth_lightmap::update_extent( const int min_z, const int max_z )
{
    extent_ = { keys_.covered_area().value_or( extent_.area ), min_z, max_z };
}

smooth_lightmap::fill_status smooth_lightmap::fill_from_snapshot(
    const render_world_snapshot &snap,
    const smooth_lighting::lightmap_fill_settings &raw_settings,
    const smooth_lighting::lightmap_fill_settings &padded_settings,
    const int min_z, const int max_z, int *out_filled_layers )
{
    const auto slice_covers = []( const render_light_z_slice &slice,
                                  const smooth_lighting::lightmap_fill_settings &s ) {
        return slice.encoded && slice.texels &&
               slice.encoded_settings.same_non_area( s ) &&
               smooth_lighting::area_covers( slice.encoded_settings.area, s.area );
    };
    const bool keys_cover_raw = keys_.covers_settings( raw_settings );
    const bool keys_cover_padded = keys_.covers_settings( padded_settings );
    bool padded_ready = true;
    for( int z = min_z; z <= max_z; ++z ) {
        if( !snap.draw_points_cache.is_z_populated( z ) ) {
            continue;
        }
        const render_light_z_slice &slice = snap.light_layer( z );
        if( ( !keys_cover_raw || keys_.needs_fill( z, slice.inputs ) ) &&
            !slice_covers( slice, raw_settings ) ) {
            return fill_status::snapshot_not_ready;
        }
        if( ( !keys_cover_padded || keys_.needs_fill( z, slice.inputs ) ) &&
            !slice_covers( slice, padded_settings ) ) {
            padded_ready = false;
        }
    }
    const smooth_lighting::lightmap_fill_settings &chosen =
        padded_ready ? padded_settings : raw_settings;
    const smooth_lighting::lightmap_fill_settings &effective = keys_.begin_frame( chosen );
    extent_ = { effective.area, min_z, max_z };
    static constexpr size_t expected_texels =
        static_cast<size_t>( smooth_lighting::lightmap_width ) * MAPSIZE_Y;
    for( int z = min_z; z <= max_z; ++z ) {
        if( !snap.draw_points_cache.is_z_populated( z ) ) {
            keys_.forget( z );
            continue;
        }
        const render_light_z_slice &slice = snap.light_layer( z );
        if( !keys_.needs_fill( z, slice.inputs ) ) {
            continue;
        }
        const std::vector<smooth_lighting::lightmap_texel> &src = *slice.texels;
        if( src.size() != expected_texels ) {
            keys_.forget( z );
            return fill_status::upload_failed;
        }
        const int layer = z + OVERMAP_DEPTH;
        std::vector<smooth_lighting::lightmap_texel> &uploaded = uploaded_[layer];
        if( src != uploaded ) {
            const SDL_Rect rect = { 0, layer * MAPSIZE_Y,
                                    effective.masks ? smooth_lighting::lightmap_width : smooth_lighting::reach_column,
                                    MAPSIZE_Y
                                  };
            if( !UpdateTexture( texture_, &rect, src.data(), smooth_lighting::lightmap_width * 4 ) ) {
                uploaded.clear();
                keys_.forget( z );
                return fill_status::upload_failed;
            }
            uploaded = src;
        }
        keys_.mark_filled( z, slice.inputs );
        if( out_filled_layers != nullptr ) {
            ++( *out_filled_layers );
        }
    }
    return fill_status::ok;
}

std::optional<smooth_lighting::light_anchor> cata_tiles::default_light_anchor(
    const TILE_CATEGORY category, const std::string &id )
{
    if( category == TILE_CATEGORY::TERRAIN ) {
        const ter_str_id ter( id );
        if( ter.is_valid() ) {
            return smooth_lighting::terrain_light_anchor( ter.obj() );
        }
        return std::nullopt;
    }
    if( category == TILE_CATEGORY::FURNITURE || category == TILE_CATEGORY::MONSTER ||
        category == TILE_CATEGORY::VEHICLE_PART ) {
        return smooth_lighting::light_anchor::base;
    }
    return std::nullopt;
}

cata_shader::memory_look cata_tiles::memory_look_from_options(
    const std::optional<cata_shader::memory_preset> active )
{
    cata_shader::memory_look look;
    look.preset = active;
    if( !active ) {
        look.custom_dark = { get_option<int>( "MEMORY_RGB_DARK_RED" ) / 255.0f,
                             get_option<int>( "MEMORY_RGB_DARK_GREEN" ) / 255.0f,
                             get_option<int>( "MEMORY_RGB_DARK_BLUE" ) / 255.0f
                           };
        look.custom_light = { get_option<int>( "MEMORY_RGB_BRIGHT_RED" ) / 255.0f,
                              get_option<int>( "MEMORY_RGB_BRIGHT_GREEN" ) / 255.0f,
                              get_option<int>( "MEMORY_RGB_BRIGHT_BLUE" ) / 255.0f
                            };
        look.custom_gamma = get_option<float>( "MEMORY_GAMMA" );
    }
    return look;
}

namespace
{

bool record_lighting_failure( smooth_lighting::failure_policy &failures,
                              const smooth_lighting::lit_failure f,
                              smooth_lighting::lighting_status &out_status )
{
    if( failures.fail( f ) ) {
        DebugLog( D_ERROR, DC_ALL ) << "smooth lighting off until the renderer is rebuilt: "
                                    << smooth_lighting::to_string( f );
        out_status = smooth_lighting::lighting_status::classic_failed;
        return true;
    }
    out_status = smooth_lighting::lighting_status::classic_this_frame;
    return false;
}

cata_shader::lit_frame make_lit_frame_state( cata_shader::variant_pass &vp,
        smooth_lightmap &lightmap, const std::string &mode, const bool iso,
        const bool night_vision )
{
    cata_shader::lit_frame frame;
    frame.lightmap = lightmap.texture();
    frame.memory = cata_tiles::memory_look_from_options( vp.active_memory_preset() );
    frame.blend_memory = get_option<bool>( "LIGHTING_MEMORY_BLEND" );
    frame.per_tile = ( mode == "smooth" );
    frame.iso = iso;
    frame.night_vision = night_vision;
    return frame;
}

} // namespace

void cata_tiles::prewarm_smooth_lighting()
{
    using smooth_lighting::lighting_status;
    if( test_mode || !tileset_ptr ) {
        return;
    }
    const std::string &mode = get_option<std::string>( "LIGHTING_MODE" );
    if( mode == "classic" ) {
        note_lighting_status( lighting_status::classic_by_option );
        return;
    }
    cata_shader::variant_pass *vp = get_shared_variant_pass();
    smooth_lightmap *lightmap = get_shared_lightmap();
    if( !vp || !vp->available() || !lightmap ) {
        note_lighting_status( lighting_status::classic_no_shader_path );
        return;
    }
    smooth_lighting::failure_policy &failures = lightmap->failures();
    failures.rebuilt( vp->resource_generation() );
    if( failures.latched() ) {
        note_lighting_status( lighting_status::classic_failed );
        return;
    }
    const auto fail_warmup = [&]( const smooth_lighting::lit_failure f ) {
        lighting_status next_status = lighting_status_;
        record_lighting_failure( failures, f, next_status );
        note_lighting_status( next_status );
    };
    if( const std::optional<smooth_lighting::lit_failure> f = lightmap->ensure_texture( renderer ) ) {
        fail_warmup( *f );
        return;
    }
    SDL_Texture_Ptr warmup_target = CreateTexture( renderer, SDL_PIXELFORMAT_RGBA32,
                                    SDL_TEXTUREACCESS_TARGET, 4, 4 );
    SDL_Texture_Ptr warmup_src = CreateTexture( renderer, SDL_PIXELFORMAT_RGBA32,
                                 SDL_TEXTUREACCESS_STATIC, 1, 1 );
    if( warmup_src ) {
        const uint32_t white_px = 0xFFFFFFFFU;
        SDL_UpdateTexture( warmup_src.get(), nullptr, &white_px, sizeof( white_px ) );
    }
    if( !warmup_target || !warmup_src ) {
        return;
    }
    scoped_render_target target_scope( renderer, warmup_target.get(), vp );
    if( !target_scope.is_valid() ) {
        display_buffer_scope_signal_recovery_required();
        drain_renderer_recovery();
        return;
    }
    const SDL_FRect dst{ 0.0f, 0.0f, 1.0f, 1.0f };
    for( const bool nv : {
             false, true
         } ) {
        const cata_shader::lit_frame frame = make_lit_frame_state(
                *vp, *lightmap, mode, is_isometric(), nv );
        const cata_shader::lit_begin_result begun = vp->begin_lit( frame );
        switch( cata_shader::action_for( begun.outcome ) ) {
            case smooth_lighting::lit_frame_action::abort_frame:
                target_scope.restore();
                display_buffer_scope_signal_recovery_required();
                drain_renderer_recovery();
                return;
            case smooth_lighting::lit_frame_action::draw_classic:
                target_scope.restore();
                if( begun.failure ) {
                    fail_warmup( *begun.failure );
                } else {
                    note_lighting_status( lighting_status::classic_no_shader_path );
                }
                return;
            case smooth_lighting::lit_frame_action::draw_lit:
                SDL_RenderTexture( renderer.get(), warmup_src.get(), nullptr, &dst );
                vp->end_lit();
                if( !vp->flush() ) {
                    target_scope.restore();
                    display_buffer_scope_signal_recovery_required();
                    drain_renderer_recovery();
                    return;
                }
                break;
        }
    }
    SDL_FlushRenderer( renderer.get() );
    if( !target_scope.restore() ) {
        display_buffer_scope_signal_recovery_required();
        drain_renderer_recovery();
    }
}

void cata_tiles::note_lighting_status( const smooth_lighting::lighting_status s )
{
    if( s != lighting_status_ ) {
        DebugLog( D_INFO, DC_ALL ) << "smooth lighting: " << smooth_lighting::to_string( s );
        lighting_status_ = s;
    }
}

bool cata_tiles::begin_smooth_lighting( const render_world_snapshot &snap,
                                        const half_open_rectangle<point> &fill_area, const int min_z, const int max_z )
{
    ccb::frame_profiler::scoped_phase prof_lighting( ccb::frame_profiler::frame_phase::draw_lighting );
    using smooth_lighting::lighting_status;
    smooth_lighting_active = false;
    const std::string &mode = get_option<std::string>( "LIGHTING_MODE" );
    if( mode == "classic" || snap.header.z_origin != 0 ) {
        note_lighting_status( lighting_status::classic_by_option );
        return false;
    }
    cata_shader::variant_pass *vp = get_shared_variant_pass();
    smooth_lightmap *lightmap = get_shared_lightmap();
    if( !vp || !vp->available() || !lightmap ) {
        note_lighting_status( lighting_status::classic_no_shader_path );
        return false;
    }
    smooth_lighting::failure_policy &failures = lightmap->failures();
    failures.rebuilt( vp->resource_generation() );
    if( failures.latched() ) {
        note_lighting_status( lighting_status::classic_failed );
        return false;
    }
    const auto fail_frame = [&]( const smooth_lighting::lit_failure f ) {
        lighting_status next_status = lighting_status_;
        record_lighting_failure( failures, f, next_status );
        note_lighting_status( next_status );
        return false;
    };
    if( const std::optional<smooth_lighting::lit_failure> f = lightmap->ensure_texture( renderer ) ) {
        return fail_frame( *f );
    }
    const cata_shader::lit_frame frame = make_lit_frame_state(
            *vp, *lightmap, mode, is_isometric(),
            nv_goggles_activated && get_option<bool>( "NV_GREEN_TOGGLE" ) );
    const cata_shader::lit_begin_result begun = vp->begin_lit( frame );
    switch( cata_shader::action_for( begun.outcome ) ) {
        case smooth_lighting::lit_frame_action::abort_frame:
            abort_lit_frame();
        case smooth_lighting::lit_frame_action::draw_classic:
            if( begun.failure ) {
                return fail_frame( *begun.failure );
            }
            note_lighting_status( lighting_status::classic_no_shader_path );
            return false;
        case smooth_lighting::lit_frame_action::draw_lit:
            break;
    }
    smooth_lighting::lightmap_fill_settings raw_settings;
    raw_settings.area = fill_area;
    raw_settings.vision_threshold = snap.header.vis_vars.vision_threshold;
    raw_settings.tint = !tint_overlay_disabled();
    raw_settings.masks = mode == "smooth_filtered";
    const int clamped_min_z = std::max( min_z, -OVERMAP_DEPTH );
    const int clamped_max_z = std::min( max_z, OVERMAP_HEIGHT );
    if( lightmap->needs_fill_snapshot( snap, raw_settings, clamped_min_z, clamped_max_z ) ) {
        smooth_lighting::lightmap_fill_settings padded_settings = raw_settings;
        if( !test_mode && smooth_terrain_camera_active() ) {
            constexpr int pan_pad = 4;
            padded_settings.area = half_open_rectangle<point>(
                                       point( std::max( 0, padded_settings.area.p_min.x - pan_pad ),
                                              std::max( 0, padded_settings.area.p_min.y - pan_pad ) ),
                                       point( std::min( MAPSIZE_X, padded_settings.area.p_max.x + pan_pad ),
                                              std::min( MAPSIZE_Y, padded_settings.area.p_max.y + pan_pad ) ) );
        }
        int filled_layers = 0;
        smooth_lightmap::fill_status status = smooth_lightmap::fill_status::ok;
        {
            ccb::frame_profiler::scoped_phase prof_fill(
                ccb::frame_profiler::frame_phase::draw_lightmap_fill );
            status = lightmap->fill_from_snapshot( snap, raw_settings, padded_settings,
                                                   clamped_min_z, clamped_max_z, &filled_layers );
        }
        if( status == smooth_lightmap::fill_status::snapshot_not_ready ) {
            vp->end_lit();
            if( snapshot_producer_ ) {
                ccb::sim::session::request_snapshot_refresh_from_ui();
            }
            note_lighting_status( lighting_status::classic_this_frame );
            return false;
        }
        if( status == smooth_lightmap::fill_status::upload_failed ) {
            vp->end_lit();
            return fail_frame( smooth_lighting::lit_failure::upload );
        }
        ccb::frame_profiler::profiler().note_lightmap_fill( filled_layers );
    } else {
        lightmap->update_extent( clamped_min_z, clamped_max_z );
    }
    failures.succeed();
    lit_extent = lightmap->extent();
    smooth_lighting_active = true;
    lit_per_tile = frame.per_tile;
    note_lighting_status( frame.per_tile ? lighting_status::smooth : lighting_status::smooth_filtered );
    return true;
}

smooth_lighting::lit_quad_params cata_tiles::prepare_lit_sprite( const texture &tex,
        const SDL_Rect &dst, const smooth_lighting::quarter_turn turn,
        const CataFlipMode flip, const tripoint_bub_ms &pos, const point &anchor,
        const bool standing )
{
    SDL_Texture *const atlas = tex.get_texture_ptr().get();
    const SDL_Rect &src = tex.get_source_rect();
    cata_assert( lit_extent.covers( pos ) );
    smooth_lighting::lit_quad_params q;
    q.screen = { static_cast<float>( dst.x ), static_cast<float>( dst.y ),
                 static_cast<float>( dst.x + dst.w ), static_cast<float>( dst.y + dst.h )
               };
    q.uv = { static_cast<float>( src.x ) / atlas->w, static_cast<float>( src.y ) / atlas->h,
             static_cast<float>( src.x + src.w ) / atlas->w, static_cast<float>( src.y + src.h ) / atlas->h
           };
    q.flip_horizontal = ( flip & SDL_FLIP_HORIZONTAL ) != 0;
    q.flip_vertical = ( flip & SDL_FLIP_VERTICAL ) != 0;
    q.turn = turn;
    q.iso = is_isometric();
    q.tile_width = static_cast<float>( tile_width );
    q.tile_height = static_cast<float>( tile_height );
    q.ground_x = static_cast<float>( anchor.x );
    q.ground_y = static_cast<float>( anchor.y + lit_ground_dy );
    q.pos = pos;
    q.standing = standing;
    return q;
}

#endif // TILES
