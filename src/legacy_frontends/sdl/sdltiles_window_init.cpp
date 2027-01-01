#include "legacy_frontends/sdl/sdltiles_android_async.h"
#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/debug.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "domains/systems/path_info.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/audio/sdlsound.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/render25d/render25d_entry.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/sdl_gamepad.h"
#include "legacy_frontends/sdl/sdl_gpu_options.h"

using namespace sdltiles_shared;

namespace
{
// Disposal slot for staged display_buffer textures left bound after a failed
// unbind. Destroying them would invalidate the active target; the gate keeps a
// later SDL_DestroyRenderer (which frees them) from racing the dtor.
gpu_handle_graveyard &setup_target_quarantine()
{
    static gpu_handle_graveyard q;
    return q;
}
} // namespace

namespace sdltiles_shared
{

void ClearScreen()
{
    SetRenderDrawColor( renderer, 0, 0, 0, 255 );
    RenderClear( renderer );
}

void InitSDL()
{
    int init_flags = SDL_INIT_VIDEO;
#if defined(SDL_SOUND)
    init_flags |= SDL_INIT_AUDIO;
#endif

#if defined(SDL_HINT_WINDOWS_DISABLE_THREAD_NAMING)
    // Requires SDL 2.0.5. Disables thread naming so that gdb works correctly
    // with the game.
    SDL_SetHint( SDL_HINT_WINDOWS_DISABLE_THREAD_NAMING, "1" );
#endif

#if defined(_WIN32) && defined(SDL_HINT_IME_SHOW_UI)
    // Requires SDL 2.0.20. Shows the native IME UI instead of using SDL's
    // broken implementation on Windows which does not show.
    SDL_SetHint( SDL_HINT_IME_SHOW_UI, "1" );
#endif

#if defined(SDL_HINT_IME_SUPPORT_EXTENDED_TEXT)
    // Requires SDL 2.0.22. Support long IME composition text.
    SDL_SetHint( SDL_HINT_IME_SUPPORT_EXTENDED_TEXT, "1" );
#endif

#if defined(SDL_HINT_WINDOWS_DPI_AWARENESS)
    SDL_SetHint( SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2" );
#endif

#if defined(SDL_HINT_APP_NAME)
    // Requires SDL 2.0.18. String used multiple ways, one of them is the game
    // identifying itself when asking to inhibit screensaver via dbus under
    // Linux.
    SDL_SetHint( SDL_HINT_APP_NAME, _( "Cataclysm: Cleanwater Bomb" ) );
#endif

    throwErrorIf( !SDL_Init( init_flags ), "SDL_Init failed" );
    throwErrorIf( !TTF_Init(), "TTF_Init failed" );
    // SDL3_image: IMG_Init removed; loading functions init on demand.

    if( atexit( SDL_Quit ) ) {
        debugmsg( "atexit failed to register SDL_Quit" );
    }
}

point compute_display_buffer_dims()
{
    // Desktop layout follows drawable pixels; Android owns its terminal size.
    return point{ TERMINAL_WIDTH * fontwidth, TERMINAL_HEIGHT * fontheight };
}

point compute_drawable_dims()
{
    if( test_drawable_override_w >= 0 && test_drawable_override_h >= 0 ) {
        return point{ test_drawable_override_w, test_drawable_override_h };
    }
    point pixels;
    GetWindowSizeInPixels( sdltiles_shared::window.get(), &pixels.x, &pixels.y );
    return pixels;
}

#if !defined(__ANDROID__)
SDL_Rect get_display_buffer_render_rect()
{
    const point b = compute_display_buffer_dims();
    const point d = compute_drawable_dims();
    if( b.x <= 0 || b.y <= 0 ) {
        return SDL_Rect{ 0, 0, 0, 0 };
    }
    const int scale = std::max( 1, std::min( d.x / b.x, d.y / b.y ) );
    return SDL_Rect{ 0, 0, b.x * scale, b.y * scale };
}
#endif

void refresh_drawable_dims()
{
    const point drawable = compute_drawable_dims();
    DrawableWidth = drawable.x;
    DrawableHeight = drawable.y;
}

#if !defined(__ANDROID__)
point desktop_terminal_size()
{
    return point{ std::max( DrawableWidth / fontwidth / scaling_factor, EVEN_MINIMUM_TERM_WIDTH ),
                  std::max( DrawableHeight / fontheight / scaling_factor, EVEN_MINIMUM_TERM_HEIGHT ) };
}
#endif

point window_size_for_pixels( const point &pixels )
{
    point logical;
    GetWindowSize( sdltiles_shared::window.get(), &logical.x, &logical.y );
    const point drawable = compute_drawable_dims();
    if( logical.x <= 0 || logical.y <= 0 || drawable.x <= 0 || drawable.y <= 0 ) {
        return pixels;
    }
    return point{
        static_cast<int>( ( static_cast<int64_t>( pixels.x ) * logical.x + drawable.x - 1 ) / drawable.x ),
        static_cast<int>( ( static_cast<int64_t>( pixels.y ) * logical.y + drawable.y - 1 ) / drawable.y )
    };
}

bool SetupRenderTarget()
{
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
    // Stage into a local so a failed bind leaves the previous display_buffer
    // intact rather than orphaning a still-referenced target.
    const point buffer_dims = compute_display_buffer_dims();
    SDL_Texture_Ptr staged = CreateTexture( renderer, SDL_PIXELFORMAT_ARGB8888,
                                            SDL_TEXTUREACCESS_TARGET, buffer_dims.x,
                                            buffer_dims.y );
    if( printErrorIf( !staged, "Failed to create window buffer" ) ) {
        return false;
    }
    cata_shader::variant_pass *vp = get_shared_variant_pass();
    {
        const bind_result r = permanent_render_target_bind( renderer, staged.get(), vp );
        if( r == bind_result::failed_in_switch ) {
            setup_target_quarantine().add( staged.release() );
            return false;
        }
        if( r != bind_result::ok ) {
            return false;
        }
    }
    ClearScreen();
    {
        const bind_result r = permanent_render_target_bind( renderer, nullptr, vp );
        if( r == bind_result::failed_in_switch || r != bind_result::ok ) {
            setup_target_quarantine().add( staged.release() );
            return false;
        }
    }
    display_buffer = std::move( staged );
#if defined(__ANDROID__)
    const SDL_Rect dst = get_android_render_rect( static_cast<float>( buffer_dims.x ),
                         static_cast<float>( buffer_dims.y ) );
    constexpr bool is_android = true;
#else
    const SDL_Rect dst = get_display_buffer_render_rect();
    constexpr bool is_android = false;
#endif
    SDL_SetTextureScaleMode( display_buffer.get(),
                             resolve_display_buffer_scale_mode(
                                 get_option<std::string>( "SCALING_MODE" ),
                                 buffer_dims.x, buffer_dims.y, dst.w, dst.h, is_android ) );
    return true;
}

#if defined(_WIN32)
// True if data/shaders contains .spv but no .dxil. Used to bias the SDL3 GPU
// device toward Vulkan when a local Windows build skipped SDL_shadercross
// install (which would have produced DXIL for the D3D12 backend) but
// glslangValidator still produced SPIR-V.
static bool only_spirv_shader_artifacts_present()
{
    namespace fs = std::filesystem;
    const fs::path shaders_dir = fs::u8path( PATH_INFO::datadir() ) / fs::u8path( "shaders" );
    std::error_code ec;
    if( !fs::is_directory( shaders_dir, ec ) ) {
        return false;
    }
    bool any_spv = false;
    for( const fs::directory_entry &entry :
         fs::directory_iterator( shaders_dir, ec ) ) {
        const std::string ext = entry.path().extension().string();
        if( ext == ".dxil" ) {
            return false;
        }
        if( ext == ".spv" ) {
            any_spv = true;
        }
    }
    return any_spv;
}
#endif

SDL_Renderer_Ptr create_game_renderer( const std::string &renderer_name, bool software )
{
    if( software ) {
        return CreateRenderer( sdltiles_shared::window, nullptr, true, false );
    }
    return CreateRenderer( sdltiles_shared::window, renderer_name.c_str(), false, true );
}

void detect_renderer_backend()
{
    direct3d_mode = false;
    const SDL_PropertiesID props = SDL_GetRendererProperties( renderer.get() );
    const char *actual_name = props != 0
                              ? SDL_GetStringProperty( props, SDL_PROP_RENDERER_NAME_STRING, "" )
                              : "";
    const char *gpu_driver = "n/a";
    SDL_GPUDevice *gpu_dev = props != 0
                             ? static_cast<SDL_GPUDevice *>( SDL_GetPointerProperty(
                                         props, SDL_PROP_RENDERER_GPU_DEVICE_POINTER, nullptr ) )
                             : nullptr;
    if( gpu_dev ) {
        const char *drv = SDL_GetGPUDeviceDriver( gpu_dev );
        if( drv ) {
            gpu_driver = drv;
        }
    }
    DebugLog( D_INFO, DC_ALL ) << "SDL renderer in use: "
                               << ( actual_name ? actual_name : "unknown" )
                               << "; backing GPU driver: " << gpu_driver;
    if( actual_name && std::string( actual_name ).find( "direct3d" ) != std::string::npos ) {
        direct3d_mode = true;
    }
}

void rebuild_geometry_strategy( bool software_renderer )
{
    DebugLog( D_INFO, DC_ALL ) << "USE_COLOR_MODULATED_TEXTURES is set to " <<
                               get_option<bool>( "USE_COLOR_MODULATED_TEXTURES" );
    ( void )software_renderer;
    // SDL3 batches RenderFillRect efficiently and the modulated texture path
    // blends differently from a plain fill (it breaks the per-frame clear), so
    // the saved option value is ignored and the default renderer is always used.
    geometry = std::make_unique<DefaultGeometryRenderer>();
}

static bool handle_android_lifecycle_watch( renderer_resource_coordinator *coord,
        const SDL_Event *event )
{
#if defined(__ANDROID__)
    switch( event->type ) {
        case CATA_APP_DIDENTERFOREGROUND:
            coord->request_recovery( renderer_recovery_severity::device_reset );
            coord->notify_lifecycle( lifecycle_state::resumed_pending_rebuild );
            return true;
        case CATA_APP_WILLENTERBACKGROUND:
        case CATA_APP_DIDENTERBACKGROUND:
            coord->notify_lifecycle( lifecycle_state::paused );
            return true;
        default:
            return false;
    }
#else
    ( void )coord;
    ( void )event;
    return false;
#endif
}

bool SDLCALL renderer_event_watch( void *userdata, SDL_Event *event )
{
    renderer_resource_coordinator *coord =
        static_cast<renderer_resource_coordinator *>( userdata );
    if( handle_android_lifecycle_watch( coord, event ) ) {
        return true;
    }
    switch( event->type ) {
        case CATA_RENDER_TARGETS_RESET:
            if( event->render.windowID == renderer_watch_window_id ) {
                coord->request_recovery( renderer_recovery_severity::targets_reset );
            }
            break;
        case CATA_RENDER_DEVICE_RESET:
            if( event->render.windowID == renderer_watch_window_id ) {
#if defined(__ANDROID__)
                coord->request_recovery( renderer_recovery_severity::device_lost );
#else
                coord->request_recovery( renderer_recovery_severity::device_reset );
#endif
            }
            break;
        case CATA_RENDER_DEVICE_LOST:
            if( event->render.windowID == renderer_watch_window_id ) {
                coord->request_recovery( renderer_recovery_severity::device_lost );
            }
            break;
        case CATA_WINDOWEVENT_RESIZED:
        case CATA_WINDOWEVENT_PIXEL_SIZE_CHANGED:
            if( event->window.windowID == renderer_watch_window_id ) {
                coord->notify_resize();
            }
            break;
        default:
            break;
    }
    return true;
}

void select_applied_memory_preset()
{
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        vp->select_memory_preset(
            cata_shader::memory_preset_from_option_value( applied_atlas_config.mode ) );
    }
}

bool SetupInitialRenderTarget( const std::optional<point> &requested_pixel_size )
{
#if !defined(__ANDROID__)
    printErrorIf( !SDL_SyncWindow( sdltiles_shared::window.get() ),
                  "Window initialization did not settle" );
    if( requested_pixel_size ) {
        const point logical = window_size_for_pixels( *requested_pixel_size );
        SetWindowSize( sdltiles_shared::window.get(), logical.x, logical.y );
        printErrorIf( !SDL_SyncWindow( sdltiles_shared::window.get() ),
                      "Initial window resize did not settle" );
    }
    GetWindowSize( sdltiles_shared::window.get(), &WindowWidth, &WindowHeight );
    refresh_drawable_dims();
    const point terminal = desktop_terminal_size();
    TERMINAL_WIDTH = terminal.x;
    TERMINAL_HEIGHT = terminal.y;
#else
    ( void )requested_pixel_size;
#endif
    return SetupRenderTarget();
}

static Uint32 configure_window_creation_flags( FullscreenMode &desired_fullscreen )
{
    Uint32 window_flags = CATA_WINDOW_RESIZABLE | CATA_WINDOW_HIGH_DPI;
#if !defined(__ANDROID__) && !defined(EMSCRIPTEN)
    const std::string fs_opt = get_option<std::string>( "FULLSCREEN" );
    if( fs_opt == "fullscreen" ) {
        desired_fullscreen = FullscreenMode::fullscreen_exclusive;
        fullscreen = true;
        SDL_SetHint( SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0" );
    } else if( fs_opt == "windowedbl" ) {
        desired_fullscreen = FullscreenMode::fullscreen_desktop;
        fullscreen = true;
        SDL_SetHint( SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "1" );
    } else if( fs_opt == "maximized" ) {
        window_flags |= CATA_WINDOW_MAXIMIZED;
    }
#endif
#if defined(EMSCRIPTEN)
    window_flags &= ~CATA_WINDOW_HIGH_DPI;
#endif
#if defined(__ANDROID__)
    window_flags = CATA_WINDOW_HIGH_DPI | CATA_WINDOW_MAXIMIZED;
#endif
    return window_flags;
}

static void configure_android_window_hints()
{
#if defined(__ANDROID__)
#if defined(SDL_HINT_ANDROID_TRAP_BACK_BUTTON )
    const bool trap_back_button = get_option<bool>( "ANDROID_TRAP_BACK_BUTTON" );
    SDL_SetHint( SDL_HINT_ANDROID_TRAP_BACK_BUTTON, trap_back_button ? "1" : "0" );
#endif
#if defined(SDL_HINT_ANDROID_SEPARATE_MOUSE_AND_TOUCH)
    SDL_SetHint( SDL_HINT_ANDROID_SEPARATE_MOUSE_AND_TOUCH, "1" );
#else
    SDL_SetHint( SDL_HINT_MOUSE_TOUCH_EVENTS, "0" );
    SDL_SetHint( SDL_HINT_TOUCH_MOUSE_EVENTS, "0" );
#endif
#endif
}

static void configure_gpu_renderer_hints()
{
#if !defined(__ANDROID__)
    const bool gpu_driver_from_env = std::getenv( "SDL_GPU_DRIVER" ) != nullptr;
    const std::string gpu_backend = get_option<std::string>( "GPU_BACKEND" );
    if( const std::optional<std::string> hint = gpu_backend_hint( gpu_backend,
            gpu_driver_from_env ) ) {
        SDL_SetHint( SDL_HINT_GPU_DRIVER, hint->c_str() );
    }
    DebugLog( D_INFO, DC_ALL ) << "GPU backend option: " << gpu_backend << " (env override: "
                               << ( gpu_driver_from_env ? "yes" : "no" ) << ")";
#endif
#if defined(_WIN32)
    SDL_SetHint( SDL_HINT_RENDER_DRIVER, "gpu,direct3d12,direct3d11,opengl" );
    if( !std::getenv( "SDL_GPU_DRIVER" )
        && !SDL_GetHint( SDL_HINT_GPU_DRIVER )
        && only_spirv_shader_artifacts_present() ) {
        SDL_SetHint( SDL_HINT_GPU_DRIVER, "vulkan" );
        dbg( D_INFO ) << "Only SPIR-V shader artifacts present; biasing SDL3 "
                      "GPU device toward Vulkan.";
    }
#else
    SDL_SetHint( SDL_HINT_RENDER_DRIVER, "gpu,opengl" );
#endif
}

static void init_win_renderer_and_target( const std::string &renderer_name,
        bool &software_renderer, const std::optional<point> &requested_pixel_size )
{
    if( !software_renderer ) {
        dbg( D_INFO ) << "Attempting to initialize accelerated SDL renderer.";
        renderer = create_game_renderer( renderer_name, false );
        if( printErrorIf( !renderer,
                          "Failed to initialize accelerated renderer, falling back to software rendering" ) ) {
            software_renderer = true;
        } else if( !SetupInitialRenderTarget( requested_pixel_size ) ) {
            dbg( D_ERROR ) <<
                           "Failed to initialize display buffer under accelerated rendering, falling back to software rendering.";
            software_renderer = true;
            display_buffer.reset();
            renderer.reset();
            display_buffer_scope_clear_recovery_required();
        }
    }
    if( software_renderer ) {
        renderer = create_game_renderer( {}, true );
        throwErrorIf( !renderer, "Failed to initialize software renderer" );
        throwErrorIf( !SetupInitialRenderTarget( requested_pixel_size ),
                      "Failed to initialize display buffer under software rendering, unable to continue." );
    }
}

void WinCreate()
{
#if defined(__ANDROID__)
    android_hover_mouse_input.deactivate();
#endif
    WindowWidth = TERMINAL_WIDTH * fontwidth * scaling_factor;
    WindowHeight = TERMINAL_HEIGHT * fontheight * scaling_factor;
    apply_tile_atlas_options();

    FullscreenMode desired_fullscreen = FullscreenMode::windowed;
    const Uint32 window_flags = configure_window_creation_flags( desired_fullscreen );

    int display = std::stoi( get_option<std::string>( "DISPLAY" ) );
    if( display < 0 || display >= GetNumVideoDisplays() ) {
        display = 0;
    }
    configure_android_window_hints();

    sdltiles_shared::window = CreateGameWindow( _( "Cataclysm: Cleanwater Bomb" ), display,
                              WindowWidth, WindowHeight, window_flags );
    throwErrorIf( !sdltiles_shared::window, "CreateWindow failed" );

#if defined(__ANDROID__)
    GetWindowSize( sdltiles_shared::window.get(), &WindowWidth, &WindowHeight );
    const point android_terminal = get_android_terminal_size();
    TERMINAL_WIDTH = android_terminal.x;
    TERMINAL_HEIGHT = android_terminal.y;
#endif
    if( desired_fullscreen != FullscreenMode::windowed ) {
        SetWindowFullscreen( sdltiles_shared::window.get(), desired_fullscreen );
    }

    std::optional<point> requested_pixel_size;
    if( desired_fullscreen == FullscreenMode::windowed && !( window_flags & CATA_WINDOW_MAXIMIZED ) ) {
        requested_pixel_size = point{ WindowWidth, WindowHeight };
    }
    pixel_format = SDL_GetWindowPixelFormat( sdltiles_shared::window.get() );
    throwErrorIf( pixel_format == SDL_PIXELFORMAT_UNKNOWN, "SDL_GetWindowPixelFormat failed" );

#if !defined(__ANDROID__)
    bool software_renderer = false;
    std::string renderer_name;
#else
    bool software_renderer = get_option<bool>( "SOFTWARE_RENDERING" );
    std::string renderer_name = software_renderer ? "software" : "";
#endif
    configure_gpu_renderer_hints();
    init_win_renderer_and_target( renderer_name, software_renderer, requested_pixel_size );
    detect_renderer_backend();
    refresh_drawable_dims();
    ccb::frame_clock::set_display_refresh_hz( GetWindowDisplayRefreshRate(
                sdltiles_shared::window.get() ) );
    ccb::frame_clock::set_vsync_enabled( !software_renderer );
    ccb::frame_clock::sync_from_options();

#if !defined(__ANDROID__)
    const point minimum = window_size_for_pixels( point { fontwidth *EVEN_MINIMUM_TERM_WIDTH * scaling_factor,
                          fontheight *EVEN_MINIMUM_TERM_HEIGHT *scaling_factor
                                                        } );
    SetWindowMinimumSize( sdltiles_shared::window.get(), minimum.x, minimum.y );
#else
    SetWindowMinimumSize( sdltiles_shared::window.get(),
                          fontwidth * EVEN_MINIMUM_TERM_WIDTH * scaling_factor,
                          fontheight * EVEN_MINIMUM_TERM_HEIGHT * scaling_factor );
    if( desired_fullscreen != FullscreenMode::windowed || ( window_flags & CATA_WINDOW_MAXIMIZED ) ) {
        GetWindowSize( sdltiles_shared::window.get(), &WindowWidth, &WindowHeight );
    }
    touch_joystick = CreateTextureFromSurface( renderer, load_image( "android/joystick.png" ) );
#endif
    ClearScreen();
    if( get_option<bool>( "ENABLE_JOYSTICK" ) ) {
        gamepad::init();
    }
    init_sound();
    rebuild_geometry_strategy( software_renderer );
    shared_variant_pass = std::make_unique<cata_shader::variant_pass>( renderer.get() );
    sdltiles_3d::on_renderer_created( renderer.get() );
    shared_lightmap = std::make_unique<smooth_lightmap>();
    select_applied_memory_preset();
    imclient = std::make_unique<cataimgui::client>( renderer, sdltiles_shared::window, geometry );
    renderer_coordinator.seed_renderer_policy( renderer_name );
    renderer_watch_window_id = SDL_GetWindowID( sdltiles_shared::window.get() );
    if( !SDL_AddEventWatch( renderer_event_watch, &renderer_coordinator ) ) {
        DebugLog( D_ERROR, DC_ALL ) << "Failed to register renderer event watch: " << SDL_GetError();
    }
}

void WinDestroy()
{
    SDL_RemoveEventWatch( renderer_event_watch, &renderer_coordinator );
#if defined(__ANDROID__)
    android_hover_mouse_input.deactivate();
    touch_joystick.reset();
#endif
    imclient.reset();
    shutdown_sound();
    store_tilecontext_safe( nullptr );
    render25d::teardown();
    sdltiles_3d::on_renderer_destroyed();
    gamepad::quit();
    geometry.reset();
    reset_shared_lightmap();
    shared_lightmap.reset();
    shared_variant_pass.reset();
    display_buffer.reset();
    renderer.reset();
    sdltiles_shared::window.reset();
}

const SDL_Color &color_as_sdl( const unsigned char color )
{
    return windowsPalette[color];
}

} // namespace sdltiles_shared

bool clear_sdl_window()
{
    display_buffer_draw_scope draw_scope;
    if( !draw_scope.should_draw() ) {
        return false;
    }
    ClearScreen();
    return true;
}

void refresh_mouse_config()
{
    using cata::options::mouse;
    ImGuiIO &io = ImGui::GetIO();
    if( !mouse.enabled ) {
        io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        if( IsCursorVisible() ) {
            HideCursor();
        }
        return;
    }

    io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    const std::string hide_mode = get_option<std::string>( "HIDE_CURSOR" );
    if( hide_mode == "show" ) {
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
        if( !IsCursorVisible() ) {
            ShowCursor();
        }
    } else {
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        if( hide_mode == "hide" && IsCursorVisible() ) {
            HideCursor();
        }
    }
}

void apply_tile_atlas_options()
{
    SetDefaultTextureScaleQuality( get_option<std::string>( "SCALING_MODE" ) );
    applied_atlas_config.mode = get_option<std::string>( "MEMORY_MAP_MODE" );
    applied_atlas_config.fingerprint =
        compute_tileset_filter_fingerprint( applied_atlas_config.mode );
    select_applied_memory_preset();
}

const tile_atlas_config &applied_tile_atlas_config()
{
    return applied_atlas_config;
}

std::optional<atlas_bake_plan> resolve_atlas_bake_plan( const std::string &memory_map_mode )
{
    if( std::getenv( "CATA_FORCE_ATLAS_VARIANTS" ) ) {
        return atlas_bake_plan{};
    }
    cata_shader::variant_pass *vp = get_shared_variant_pass();
    bool shader_variants = false;
    if( vp ) {
        switch( vp->ensure_probed() ) {
            case cata_shader::probe_state::unsafe:
                display_buffer_scope_signal_recovery_required();
                return std::nullopt;
            case cata_shader::probe_state::available:
                shader_variants = true;
                break;
            case cata_shader::probe_state::unavailable:
                break;
        }
        if( vp->shader_fault() ) {
            return atlas_bake_plan{};
        }
    }
    if( test_shader_variants_override ) {
        shader_variants = *test_shader_variants_override;
    }
    const bool tint_shader = vp && vp->tint_available();
    return compute_atlas_bake_plan( shader_variants,
                                    cata_shader::memory_preset_from_option_value( memory_map_mode ),
                                    tint_shader );
}

#endif // TILES
