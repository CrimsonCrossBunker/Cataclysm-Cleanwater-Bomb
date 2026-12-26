#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/path_info.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/tile_preparation.h"

using namespace sdltiles_shared;

namespace
{

bool test_fixture_acquired_video = false;
bool test_fixture_had_prior_driver = false;
std::string test_fixture_prior_driver;

struct {
    int terminal_width;
    int terminal_height;
    int fontwidth;
    int fontheight;
    int scaling_factor;
    int window_width;
    int window_height;
    int drawable_width;
    int drawable_height;
    Uint32 pixel_format;
    bool direct3d_mode;
    bool needupdate;
    bool recovery_redraw_pending;
    unsigned curses_render_epoch;
} test_fixture_saved;

void set_videodriver_env( const char *const value )
{
    SDL_SetEnvironmentVariable( SDL_GetEnvironment(), "SDL_VIDEODRIVER", value, true );
}

void clear_videodriver_env()
{
    SDL_UnsetEnvironmentVariable( SDL_GetEnvironment(), "SDL_VIDEODRIVER" );
}

void restore_videodriver_env()
{
    if( test_fixture_had_prior_driver ) {
        set_videodriver_env( test_fixture_prior_driver.c_str() );
    } else {
        clear_videodriver_env();
    }
}

} // namespace

void renderer_recovery_test_support::reset_coordinator()
{
    renderer_resource_coordinator &c = renderer_coordinator;
    if( !c.replay_quarantine_.empty() ) {
        if( renderer ) {
            c.replay_quarantine_.drain_live_renderer();
        } else {
            c.replay_quarantine_.abandon_pre_lost_renderer();
        }
    }
    c.planner_.reset();
    c.atlas_upload_depth_ = 0;
    c.renderer_resource_generation_ = 0;
    c.renderer_instance_generation_ = 0;
    c.gpu_textures_generation_ = 0;
    c.display_buffer_w_ = 0;
    c.display_buffer_h_ = 0;
    c.renderer_name_.clear();
    c.software_renderer_ = false;
    c.pending_severity_.store( renderer_recovery_severity::none );
    c.pending_resize_epoch_.store( 0 );
    c.lifecycle_epoch_.store( 0 );
    c.test_phase_action_ = renderer_resource_coordinator::test_phase_action::none;
    c.test_phase_countdown_ = 0;
    c.test_phase_fault_fired_ = false;
    c.test_replay_pause_countdown_ = 0;
    c.test_mode2_interrupt_countdown_ = 0;
    c.test_mode2_interrupt_ = atlas_upload_interrupt::none;
}

std::unique_ptr<cata_tiles> renderer_recovery_test_support::make_test_tiles(
    const std::shared_ptr<const tileset> &ts )
{
    std::unique_ptr<cata_tiles> tiles = std::make_unique<cata_tiles>( renderer, geometry, ts_cache );
    tiles->store_tileset_ptr( ts );
    tiles->set_draw_scale( 16 );
    return tiles;
}

void renderer_recovery_test_support::draw_test_map( cata_tiles &tiles,
        const tripoint_bub_ms &center, const int w, const int h )
{
    std::multimap<point, formatted_text> overlay_strings;
    color_block_overlay_container color_blocks;
    tiles.draw( point::zero, center, w * tiles.tile_width, h * tiles.tile_height, overlay_strings,
                color_blocks );
}

SDL_Texture *renderer_recovery_test_support::tint_mask( const cata_tiles &tiles )
{
    return tiles.tint_mask_tex.get();
}

std::size_t renderer_recovery_test_support::cached_map_tile_count( cata_tiles &tiles, const int z )
{
    std::size_t count = 0;
    for( const draw_points_cache_t::row_vec &row : tiles.draw_points_cache_.tiles[z] ) {
        count += row.size();
    }
    return count;
}

const draw_points_cache_t::level_rows &renderer_recovery_test_support::cached_map_rows(
    cata_tiles &tiles, const int z )
{
    return tiles.draw_points_cache_.tiles[z];
}

void renderer_recovery_test_support::draw_test_overmap( cata_tiles &tiles,
        const tripoint_abs_omt &center )
{
    const bool acquired_ttf = TTF_WasInit() == 0 && TTF_Init();
    Font_Ptr test_font = Font::load_font( renderer, pixel_format, PATH_INFO::fontdir() + "unifont.ttf",
                                          16, 8, 16, windowsPalette, false );
    font.swap( test_font );
    on_out_of_scope restore_font( [&test_font, acquired_ttf]() {
        font.swap( test_font );
        test_font.reset();
        if( acquired_ttf ) {
            TTF_Quit();
        }
    } );
    tiles.draw_om( point::zero, center, false );
}

void renderer_recovery_test_support::log_draw_light( cata_tiles &tiles,
        std::vector<drawn_sprite_record> *log )
{
    tiles.test_draw_light_log = log;
}

void renderer_recovery_test_support::set_has_animated_tiles( cata_tiles &tiles,
        const bool animated )
{
    tiles.has_animated_tiles_ = animated;
}

bool renderer_recovery_test_support::setup_software_renderer()
{
    return setup_renderer( "software" );
}

bool renderer_recovery_test_support::setup_renderer( const std::string &driver )
{
    if( renderer || sdltiles_shared::window ) {
        return false;
    }
    cata_shader::test_reset_seams();
    cata_shader::clear_reprobe();
    const char *const prior = SDL_getenv( "SDL_VIDEODRIVER" );
    test_fixture_had_prior_driver = prior != nullptr;
    test_fixture_prior_driver = prior != nullptr ? prior : std::string();
    if( driver == "software" ) {
        set_videodriver_env( "dummy" );
    }

    test_fixture_acquired_video = !SDL_WasInit( SDL_INIT_VIDEO );
    if( test_fixture_acquired_video ) {
        const bool inited = SDL_InitSubSystem( SDL_INIT_VIDEO );
        if( !inited ) {
            test_fixture_acquired_video = false;
            restore_videodriver_env();
            return false;
        }
    }

    test_fixture_saved = {
        TERMINAL_WIDTH, TERMINAL_HEIGHT, fontwidth, fontheight, scaling_factor,
        WindowWidth, WindowHeight, DrawableWidth, DrawableHeight, pixel_format, direct3d_mode,
        needupdate, recovery_redraw_pending,
        cata_cursesport::curses_render_epoch.load( std::memory_order_acquire )
    };
    recovery_redraw_pending = false;

    TERMINAL_WIDTH = 8;
    TERMINAL_HEIGHT = 8;
    fontwidth = 8;
    fontheight = 8;
    scaling_factor = 1;
    WindowWidth = TERMINAL_WIDTH * fontwidth * scaling_factor;
    WindowHeight = TERMINAL_HEIGHT * fontheight * scaling_factor;

    sdltiles_shared::window = CreateGameWindow( "", 0, WindowWidth, WindowHeight, CATA_WINDOW_HIDDEN );
    if( !sdltiles_shared::window ) {
        teardown_software_renderer();
        return false;
    }
    renderer = create_game_renderer( driver, driver == "software" );
    if( !renderer ) {
        teardown_software_renderer();
        return false;
    }
    detect_renderer_backend();
    pixel_format = SDL_PIXELFORMAT_ARGB8888;
    shared_variant_pass = std::make_unique<cata_shader::variant_pass>( renderer.get() );
    shared_lightmap = std::make_unique<smooth_lightmap>();
    apply_tile_atlas_options();
    geometry = std::make_unique<DefaultGeometryRenderer>();
    if( !SetupRenderTarget() ) {
        teardown_software_renderer();
        return false;
    }
    refresh_drawable_dims();
    renderer_coordinator.seed_renderer_policy( driver );
    renderer_coordinator.finish_bootstrap();
    return true;
}

bool renderer_recovery_test_support::install_character_preview_targets()
{
    if( tilecontext ) {
        return false;
    }
    store_tilecontext_safe( std::make_shared<cata_tiles>( renderer, geometry, ts_cache ) );
    tilecontext->char_preview_work_tex = CreateTexture( renderer, SDL_PIXELFORMAT_ARGB8888,
                                         SDL_TEXTUREACCESS_TARGET, 8, 8 );
    tilecontext->char_preview_tex = CreateTexture( renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_TARGET, 4, 4 );
    return tilecontext->char_preview_work_tex && tilecontext->char_preview_tex;
}

bool renderer_recovery_test_support::has_character_preview_targets()
{
    return tilecontext && ( tilecontext->char_preview_work_tex || tilecontext->char_preview_tex );
}

bool renderer_recovery_test_support::tile_preparation_used_workers()
{
    return tilecontext && tilecontext->preparation_ && tilecontext->preparation_->used_workers();
}

void renderer_recovery_test_support::remove_character_preview_context()
{
    store_tilecontext_safe( nullptr );
}

void renderer_recovery_test_support::teardown_software_renderer()
{
    fixture_font.reset();
    if( test_fixture_acquired_ttf ) {
        TTF_Quit();
        test_fixture_acquired_ttf = false;
    }
    ts_cache.release_live_atlases();
    reset_display_buffer_scope_for_test();
    recovery_redraw_pending = false;
    reset_coordinator();
    geometry.reset();
    reset_shared_lightmap();
    shared_lightmap.reset();
    shared_variant_pass.reset();
    cata_shader::test_reset_seams();
    cata_shader::clear_reprobe();
    test_shader_variants_override.reset();
    override_text_atlas( std::nullopt );
    display_buffer.reset();
    renderer.reset();
    sdltiles_shared::window.reset();

    TERMINAL_WIDTH = test_fixture_saved.terminal_width;
    TERMINAL_HEIGHT = test_fixture_saved.terminal_height;
    fontwidth = test_fixture_saved.fontwidth;
    fontheight = test_fixture_saved.fontheight;
    scaling_factor = test_fixture_saved.scaling_factor;
    WindowWidth = test_fixture_saved.window_width;
    WindowHeight = test_fixture_saved.window_height;
    DrawableWidth = test_fixture_saved.drawable_width;
    DrawableHeight = test_fixture_saved.drawable_height;
    pixel_format = test_fixture_saved.pixel_format;
    direct3d_mode = test_fixture_saved.direct3d_mode;
    needupdate = test_fixture_saved.needupdate;
    recovery_redraw_pending = test_fixture_saved.recovery_redraw_pending;
    test_drawable_override_w = -1;
    test_drawable_override_h = -1;
    cata_cursesport::curses_render_epoch.store(
        test_fixture_saved.curses_render_epoch, std::memory_order_release );

    if( test_fixture_acquired_video ) {
        SDL_QuitSubSystem( SDL_INIT_VIDEO );
        test_fixture_acquired_video = false;
    }
    restore_videodriver_env();
}

std::shared_ptr<const tileset> renderer_recovery_test_support::install_synthetic_bundle(
    const std::string &tileset_id, const std::string &memory_map_mode,
    const uint64_t renderer_instance_generation, const uint64_t gpu_textures_generation )
{
    const std::optional<atlas_bake_plan> plan = resolve_atlas_bake_plan( memory_map_mode );
    if( !plan ) {
        renderer_coordinator.request_recovery( renderer_recovery_severity::device_lost );
        return nullptr;
    }
    return install_synthetic_bundle( tileset_id, memory_map_mode, renderer_instance_generation,
                                     gpu_textures_generation, *plan );
}

std::shared_ptr<const tileset> renderer_recovery_test_support::install_synthetic_bundle(
    const std::string &tileset_id, const std::string &memory_map_mode,
    const uint64_t renderer_instance_generation, const uint64_t gpu_textures_generation,
    const atlas_bake_plan &plan, const bool with_highlight, const std::vector<std::string> &tile_ids )
{
    std::vector<std::pair<std::string, tile_type>> tiles;
    for( const std::string &id : tile_ids ) {
        tile_type tile;
        tile.fg.add( std::vector<int> { 0 }, 1 );
        tiles.emplace_back( id, std::move( tile ) );
    }
    return install_tiles_bundle( tileset_id, memory_map_mode, renderer_instance_generation,
                                 gpu_textures_generation, plan, with_highlight, tiles );
}

std::shared_ptr<const tileset> renderer_recovery_test_support::install_tiles_bundle(
    const std::string &tileset_id, const std::string &memory_map_mode,
    const uint64_t renderer_instance_generation, const uint64_t gpu_textures_generation,
    const atlas_bake_plan &plan, const bool with_highlight,
    const std::vector<std::pair<std::string, tile_type>> &tiles )
{
    std::shared_ptr<tileset> ts = std::make_shared<tileset>();
    ts->tileset_id = tileset_id;
    for( const std::pair<std::string, tile_type> &t : tiles ) {
        ts->create_tile_type( t.first, tile_type( t.second ) );
    }
    atlas_replay_descriptor desc;
    desc.image_path_u8 = "tests/data/renderer_recovery_atlas.png";
    desc.sprite_width = 1;
    desc.sprite_height = 1;
    desc.atlas_offset = 0;
    desc.expected_tilecount = 1;
    if( with_highlight ) {
        ts->tile_width = 1;
        ts->tile_height = 1;
        ts->set_default_item_highlight_index( 1 );
    }
    return upload_test_bundle( std::move( ts ), desc, memory_map_mode, renderer_instance_generation,
                               gpu_textures_generation, plan );
}

std::shared_ptr<const tileset> renderer_recovery_test_support::install_atlas_bundle(
    const std::string &tileset_id, const std::string &image_path, const point &sprite_size,
    const int tilecount )
{
    std::shared_ptr<tileset> ts = std::make_shared<tileset>();
    ts->tileset_id = tileset_id;
    atlas_replay_descriptor desc;
    desc.image_path_u8 = image_path;
    desc.sprite_width = sprite_size.x;
    desc.sprite_height = sprite_size.y;
    desc.atlas_offset = 0;
    desc.expected_tilecount = tilecount;
    return upload_test_bundle( std::move( ts ), desc, "color_pixel_darken",
                               renderer_coordinator.instance_generation(), renderer_coordinator.textures_generation(),
                               atlas_bake_plan{} );
}

std::shared_ptr<const tileset> renderer_recovery_test_support::upload_test_bundle(
    std::shared_ptr<tileset> ts, const atlas_replay_descriptor &desc,
    const std::string &memory_map_mode, const uint64_t renderer_instance_generation,
    const uint64_t gpu_textures_generation, const atlas_bake_plan &plan )
{
    ts->append_atlas_descriptor( desc );
    ts->set_memory_map_mode_at_upload( memory_map_mode );
    tileset_cache::loader::upload_atlases( *ts, renderer, memory_map_mode,
                                           compute_tileset_filter_fingerprint( memory_map_mode ), plan,
                                           ts->get_atlas_descriptors(),
                                           renderer_instance_generation,
                                           gpu_textures_generation, false );
    ts->set_upload_generations( renderer_instance_generation, gpu_textures_generation );
    const tileset_cache_key key {
        ts->tileset_id, memory_map_mode, compute_tileset_filter_fingerprint( memory_map_mode )
    };
    ts_cache.track_bundle( key, ts );
    return ts;
}

point renderer_recovery_test_support::character_preview_size( const Character &ch, int scale )
{
    auto ts = std::const_pointer_cast<tileset>( install_synthetic_bundle(
                  "character_preview_test", "color_pixel_sepia_light",
                  renderer_coordinator.instance_generation(), renderer_coordinator.textures_generation() ) );
    ts->tile_width = 1;
    ts->tile_height = 1;
    tile_type player_tile;
    player_tile.fg.add( std::vector<int> { 0 }, 1 );
    ts->create_tile_type( "player_male", tile_type( player_tile ) );
    ts->create_tile_type( "player_female", tile_type( player_tile ) );
    cata_tiles preview( renderer, geometry, ts_cache );
    preview.store_tileset_ptr( ts );
    point size;
    preview.render_character_preview( ch, scale, size.x, size.y );
    return size;
}

std::shared_ptr<const tileset>
renderer_recovery_test_support::install_synthetic_bundle_with_highlight(
    const std::string &tileset_id, const std::string &memory_map_mode,
    const uint64_t renderer_instance_generation, const uint64_t gpu_textures_generation )
{
    return install_synthetic_bundle( tileset_id, memory_map_mode, renderer_instance_generation,
                                     gpu_textures_generation, atlas_bake_plan{}, true );
}

atlas_replay_quarantine::gate renderer_recovery_test_support::populate_mode2_quarantine(
    atlas_replay_quarantine &quarantine )
{
    tileset ts;
    ts.tileset_id = "synthetic_mode2_ts";
    atlas_replay_descriptor desc;
    desc.image_path_u8 = "tests/data/renderer_recovery_atlas.png";
    desc.sprite_width = 1;
    desc.sprite_height = 1;
    desc.atlas_offset = 0;
    desc.expected_tilecount = 1;
    ts.append_atlas_descriptor( desc );
    int polls = 0;
    const atlas_upload_poll poll = [&polls]() {
        return ++polls >= 3 ? atlas_upload_interrupt::texture_resources_invalidated
               : atlas_upload_interrupt::none;
    };
    tileset_cache::loader::upload_atlases( ts, renderer, "color_pixel_sepia_light",
                                           compute_tileset_filter_fingerprint( "color_pixel_sepia_light" ),
                                           atlas_bake_plan{}, ts.get_atlas_descriptors(),
                                           renderer_coordinator.instance_generation(),
                                           renderer_coordinator.textures_generation(),
                                           false, poll, &quarantine );
    cata_assert( !quarantine.empty() );
    return quarantine.last_batch_gate();
}

std::shared_ptr<const tileset> renderer_recovery_test_support::fetch_cached_bundle(
    const std::string &tileset_id, const std::string &memory_map_mode,
    const uint64_t current_renderer_instance_gen, const uint64_t current_gpu_textures_gen )
{
    return ts_cache.load_tileset( tileset_id, renderer, false, false, false, false,
                                  memory_map_mode, current_renderer_instance_gen,
                                  current_gpu_textures_gen );
}

bool renderer_recovery_test_support::cache_lookup_is_fresh(
    const std::string &tileset_id, const std::string &memory_map_mode,
    const uint64_t current_renderer_instance_gen, const uint64_t current_gpu_textures_gen )
{
    const tileset_cache_key key {
        tileset_id, memory_map_mode, compute_tileset_filter_fingerprint( memory_map_mode )
    };
    return ts_cache.find_fresh_cached( key, current_renderer_instance_gen,
                                       current_gpu_textures_gen ) != nullptr;
}

void renderer_recovery_test_support::arm_phase_fail_retry( const int phase_countdown )
{
    cata_assert( phase_countdown > 0 );
    renderer_coordinator.test_phase_action_ =
        renderer_resource_coordinator::test_phase_action::fail_retry;
    renderer_coordinator.test_phase_countdown_ = phase_countdown;
    renderer_coordinator.test_phase_fault_fired_ = false;
}

void renderer_recovery_test_support::arm_phase_queue_device_reset( const int phase_countdown )
{
    cata_assert( phase_countdown > 0 );
    renderer_coordinator.test_phase_action_ =
        renderer_resource_coordinator::test_phase_action::queue_device_reset;
    renderer_coordinator.test_phase_countdown_ = phase_countdown;
    renderer_coordinator.test_phase_fault_fired_ = false;
}

void renderer_recovery_test_support::arm_replay_pause( const int poll_countdown )
{
    cata_assert( poll_countdown > 0 );
    renderer_coordinator.test_replay_pause_countdown_ = poll_countdown;
}

void renderer_recovery_test_support::arm_mode2_interrupt( const int poll_countdown,
        const atlas_upload_interrupt interrupt )
{
    cata_assert( poll_countdown > 0 );
    renderer_coordinator.test_mode2_interrupt_countdown_ = poll_countdown;
    renderer_coordinator.test_mode2_interrupt_ = interrupt;
}

void renderer_recovery_test_support::arm_probe_unsafe( const int count )
{
    cata_assert( count > 0 );
    cata_shader::test_arm_probe_unsafe( count );
}

int renderer_recovery_test_support::probe_unsafe_remaining()
{
    return cata_shader::test_probe_unsafe_remaining();
}

void renderer_recovery_test_support::arm_flush_failure()
{
    cata_shader::test_arm_flush_failure();
}

void renderer_recovery_test_support::mark_shader_fault()
{
    cata_assert( shared_variant_pass );
    shared_variant_pass->shader_fault_ = true;
}

void renderer_recovery_test_support::simulate_draw_bind_failure()
{
    cata_assert( shared_variant_pass );
    shared_variant_pass->note_draw_bind_failure( false );
    display_buffer_scope_signal_recovery_required();
}

int renderer_recovery_test_support::variant_probe_count()
{
    return cata_shader::test_probe_runs();
}

bool renderer_recovery_test_support::run_present_gate()
{
    return present_gate();
}

void renderer_recovery_test_support::override_shader_variants_available(
    const std::optional<bool> available )
{
    test_shader_variants_override = available;
}

bool renderer_recovery_test_support::replay_quarantine_empty()
{
    return renderer_coordinator.replay_quarantine_.empty();
}

bool renderer_recovery_test_support::phase_fault_fired()
{
    return renderer_coordinator.test_phase_fault_fired_;
}

std::unique_ptr<cataimgui::client> renderer_recovery_test_support::make_imgui_client()
{
    return std::make_unique<cataimgui::client>( renderer, sdltiles_shared::window, geometry );
}

bool renderer_recovery_test_support::setup_initial_display_buffer(
    const std::optional<point> &requested_pixel_size )
{
    return SetupInitialRenderTarget( requested_pixel_size );
}

void renderer_recovery_test_support::set_scaling_and_resize_window( const int scaling,
        const int window_w, const int window_h )
{
    scaling_factor = scaling;
    SetWindowSize( sdltiles_shared::window.get(), window_w, window_h );
    renderer_coordinator.notify_resize();
}

void renderer_recovery_test_support::current_display_buffer_dims( int &w, int &h )
{
    get_display_buffer_dims( &w, &h );
}

void renderer_recovery_test_support::current_window_metrics( int &window_w, int &window_h,
        int &font_w, int &font_h, int &scaling, int &min_term_w, int &min_term_h )
{
    window_w = WindowWidth;
    window_h = WindowHeight;
    font_w = fontwidth;
    font_h = fontheight;
    scaling = scaling_factor;
    min_term_w = EVEN_MINIMUM_TERM_WIDTH;
    min_term_h = EVEN_MINIMUM_TERM_HEIGHT;
}

void renderer_recovery_test_support::current_drawable_dims( int &w, int &h )
{
    w = DrawableWidth;
    h = DrawableHeight;
}

std::optional<point> renderer_recovery_test_support::text_cell_at_window_point(
    const point &window_point, const catacurses::window &capture_win )
{
    const SDL_Point buffer_point = window_to_display_buffer_coords(
                                       SDL_Point{ window_point.x, window_point.y } );
    input_context context( "SCALED_POINTER_TEST" );
    context.coordinate_input_received = true;
    context.coordinate = point( buffer_point.x, buffer_point.y );
    return context.get_coordinates_text( capture_win );
}

std::optional<point> renderer_recovery_test_support::map_cell_at_window_point(
    const point &window_point, const catacurses::window &capture_win,
    const point &center )
{
    const SDL_Point buffer_point = window_to_display_buffer_coords(
                                       SDL_Point{ window_point.x, window_point.y } );
    input_context context( "SCALED_POINTER_TEST" );
    context.coordinate_input_received = true;
    context.coordinate = point( buffer_point.x, buffer_point.y );
    const std::optional<tripoint_bub_ms> mapped = context.get_coordinates(
                capture_win, center, true );
    return mapped ? std::optional<point>( mapped->xy().raw() ) : std::nullopt;
}

void renderer_recovery_test_support::override_drawable_pixels( const int w, const int h )
{
    test_drawable_override_w = w;
    test_drawable_override_h = h;
    renderer_coordinator.notify_resize();
}

void renderer_recovery_test_support::set_needupdate( const bool armed )
{
    needupdate = armed;
}

bool renderer_recovery_test_support::needupdate_armed()
{
    return needupdate;
}

void renderer_recovery_test_support::pause_during_draw_scope( bool &bound_during,
        bool &null_after )
{
    {
        display_buffer_draw_scope scope;
        bound_during = !display_buffer_scope_is_invalid()
                       && GetRenderTarget( renderer ) == display_buffer.get();
        renderer_coordinator.notify_lifecycle( lifecycle_state::paused );
    }
    null_after = GetRenderTarget( renderer ) == nullptr;
}

#endif // TILES
