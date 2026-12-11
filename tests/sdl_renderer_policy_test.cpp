#if defined(TILES)

#include <memory>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "domains/systems/debug.h"
#include "legacy_frontends/sdl/sdl_renderer_policy.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/smooth_lighting.h"

TEST_CASE( "compatible_renderer_preserves_software_surface_rendering",
           "[nogame][tiles][sdl3][renderer_policy]" )
{
    SDL_Surface_Ptr surface( SDL_CreateSurface( 4, 4, SDL_PIXELFORMAT_RGBA32 ) );
    REQUIRE( surface );
    const SDL_PropertiesID properties = SDL_CreateProperties();
    REQUIRE( properties );
    on_out_of_scope destroy_properties( [properties] { SDL_DestroyProperties( properties ); } );
    REQUIRE( SDL_SetPointerProperty( properties, SDL_PROP_RENDERER_CREATE_SURFACE_POINTER,
                                     surface.get() ) );
    REQUIRE( SDL_SetStringProperty( properties, SDL_PROP_RENDERER_CREATE_NAME_STRING,
                                    "software" ) );
    SDL_Renderer_Ptr renderer( create_compatible_renderer( properties ) );
    REQUIRE( renderer );
    CHECK( std::string( SDL_GetRendererName( renderer.get() ) ) == "software" );
    REQUIRE( SDL_SetRenderDrawColor( renderer.get(), 32, 96, 160, 255 ) );
    REQUIRE( SDL_RenderClear( renderer.get() ) );
    REQUIRE( SDL_RenderPresent( renderer.get() ) );
    Uint8 red = 0;
    Uint8 green = 0;
    Uint8 blue = 0;
    Uint8 alpha = 0;
    REQUIRE( SDL_ReadSurfacePixel( surface.get(), 0, 0, &red, &green, &blue, &alpha ) );
    CHECK( red == 32 );
    CHECK( green == 96 );
    CHECK( blue == 160 );
    CHECK( alpha == 255 );
}

TEST_CASE( "compatible_renderer_preserves_creation_errors_and_properties",
           "[nogame][tiles][sdl3][renderer_policy]" )
{
    SDL_Surface_Ptr surface( SDL_CreateSurface( 4, 4, SDL_PIXELFORMAT_RGBA32 ) );
    REQUIRE( surface );
    const SDL_PropertiesID properties = SDL_CreateProperties();
    REQUIRE( properties );
    on_out_of_scope destroy_properties( [properties] { SDL_DestroyProperties( properties ); } );
    REQUIRE( SDL_SetStringProperty( properties, SDL_PROP_RENDERER_CREATE_NAME_STRING,
                                    "ccb_nonexistent_renderer" ) );
    SDL_Renderer_Ptr renderer( create_compatible_renderer( properties ) );
    CHECK_FALSE( renderer );
    CHECK_FALSE( std::string( SDL_GetError() ).empty() );
    CHECK( std::string( SDL_GetStringProperty( properties,
                        SDL_PROP_RENDERER_CREATE_NAME_STRING, "" ) ) ==
           "ccb_nonexistent_renderer" );
    CHECK( SDL_GetPointerProperty( properties, SDL_PROP_RENDERER_CREATE_SURFACE_POINTER,
                                   nullptr ) == nullptr );
    REQUIRE( SDL_SetPointerProperty( properties, SDL_PROP_RENDERER_CREATE_SURFACE_POINTER,
                                     surface.get() ) );
    REQUIRE( SDL_SetStringProperty( properties, SDL_PROP_RENDERER_CREATE_NAME_STRING,
                                    "software" ) );
    renderer.reset( create_compatible_renderer( properties ) );
    REQUIRE( renderer );
    CHECK( std::string( SDL_GetRendererName( renderer.get() ) ) == "software" );
    SDL_ClearError();
}

TEST_CASE( "render_target_scope_refuses_failed_shader_pass_before_flushing_draws",
           "[nogame][tiles][sdl3][renderer_policy]" )
{
    SDL_Surface_Ptr surface( SDL_CreateSurface( 4, 4, SDL_PIXELFORMAT_RGBA32 ) );
    REQUIRE( surface );
    REQUIRE( SDL_FillSurfaceRect( surface.get(), nullptr,
                                  SDL_MapSurfaceRGBA( surface.get(), 0, 0, 0, 255 ) ) );
    SDL_Renderer_Ptr renderer( SDL_CreateSoftwareRenderer( surface.get() ) );
    REQUIRE( renderer );
    cata_shader::variant_pass variants( renderer.get() );
    on_out_of_scope reset_boundary( [] {
        display_buffer_scope_clear_recovery_required();
        cata_shader::test_reset_seams();
    } );
    SDL_Texture_Ptr target( SDL_CreateTexture( renderer.get(), SDL_PIXELFORMAT_RGBA32,
                            SDL_TEXTUREACCESS_TARGET, 4, 4 ) );
    REQUIRE( target );
    REQUIRE( SDL_SetRenderDrawColor( renderer.get(), 32, 96, 160, 255 ) );
    REQUIRE( SDL_RenderFillRect( renderer.get(), nullptr ) );
    SECTION( "entering a target" ) {
        cata_shader::test_arm_flush_failure();
        scoped_render_target scope( renderer, target.get(), &variants );
        CHECK_FALSE( scope.is_valid() );
    }
    SECTION( "restoring a target" ) {
        REQUIRE( SDL_FlushRenderer( renderer.get() ) );
        REQUIRE( SDL_FillSurfaceRect( surface.get(), nullptr,
                                      SDL_MapSurfaceRGBA( surface.get(), 0, 0, 0, 255 ) ) );
        scoped_render_target scope( renderer, nullptr, &variants );
        REQUIRE( scope.is_valid() );
        REQUIRE( SDL_RenderFillRect( renderer.get(), nullptr ) );
        cata_shader::test_arm_flush_failure();
        REQUIRE_FALSE( debug_has_error_been_observed() );
        CHECK_FALSE( scope.restore() );
        CHECK( debug_has_error_been_observed() );
        debug_reset_error_observed();
    }
    SECTION( "recovery already pending" ) {
        renderer_boundary_signal_recovery_required();
        CHECK( permanent_render_target_bind( renderer, target.get(), &variants ) ==
               bind_result::refused_pre_switch );
    }
    CHECK( SDL_GetRenderTarget( renderer.get() ) == nullptr );
    Uint8 red = 255;
    Uint8 green = 255;
    Uint8 blue = 255;
    Uint8 alpha = 0;
    REQUIRE( SDL_ReadSurfacePixel( surface.get(), 0, 0, &red, &green, &blue, &alpha ) );
    CHECK( red == 0 );
    CHECK( green == 0 );
    CHECK( blue == 0 );
    CHECK( alpha == 255 );
}

#if defined(_WIN32)

TEST_CASE( "compatible_renderer_keeps_gpu_vulkan_available",
           "[.][nogame][tiles][sdl3][renderer_backend]" )
{
    REQUIRE( SDL_InitSubSystem( SDL_INIT_VIDEO ) );
    on_out_of_scope quit_video( [] { SDL_QuitSubSystem( SDL_INIT_VIDEO ); } );
    std::unique_ptr<SDL_GPUDevice, decltype( &SDL_DestroyGPUDevice )> device(
        SDL_CreateGPUDevice( SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan" ), SDL_DestroyGPUDevice );
    if( !device ) {
        WARN( "SDL GPU/Vulkan unavailable: " << SDL_GetError() );
        return;
    }
    SDL_Window_Ptr window( SDL_CreateWindow( "renderer Vulkan regression", 16, 16,
                           SDL_WINDOW_HIDDEN ) );
    REQUIRE( window );
    const SDL_PropertiesID properties = SDL_CreateProperties();
    REQUIRE( properties );
    on_out_of_scope destroy_properties( [properties] { SDL_DestroyProperties( properties ); } );
    REQUIRE( SDL_SetPointerProperty( properties, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER,
                                     window.get() ) );
    REQUIRE( SDL_SetStringProperty( properties, SDL_PROP_RENDERER_CREATE_NAME_STRING, "gpu" ) );
    REQUIRE( SDL_SetPointerProperty( properties, SDL_PROP_RENDERER_CREATE_GPU_DEVICE_POINTER,
                                     device.get() ) );
    SDL_Renderer_Ptr renderer( create_compatible_renderer( properties ) );
    REQUIRE( renderer );
    CHECK( std::string( SDL_GetRendererName( renderer.get() ) ) == "gpu" );
    CHECK( SDL_GetGPURendererDevice( renderer.get() ) == device.get() );
    CHECK( std::string( SDL_GetGPUDeviceDriver( device.get() ) ) == "vulkan" );
}

TEST_CASE( "gpu_direct3d12_survives_shader_uniform_rollover_and_render_target_switches",
           "[.][tiles][sdl3][renderer_backend]" )
{
    REQUIRE( SDL_InitSubSystem( SDL_INIT_VIDEO ) );
    on_out_of_scope quit_video( [] { SDL_QuitSubSystem( SDL_INIT_VIDEO ); } );
    std::unique_ptr<SDL_GPUDevice, decltype( &SDL_DestroyGPUDevice )> device(
        SDL_CreateGPUDevice( SDL_GPU_SHADERFORMAT_DXIL, false, "direct3d12" ),
        SDL_DestroyGPUDevice );
    if( !device ) {
        WARN( "SDL GPU/D3D12 unavailable: " << SDL_GetError() );
        return;
    }
    REQUIRE( std::string( SDL_GetGPUDeviceDriver( device.get() ) ) == "direct3d12" );
    SDL_Window_Ptr window( SDL_CreateWindow( "renderer backend regression", 16, 16,
                           SDL_WINDOW_HIDDEN ) );
    REQUIRE( window );

    const SDL_PropertiesID properties = SDL_CreateProperties();
    REQUIRE( properties );
    on_out_of_scope destroy_properties( [properties] { SDL_DestroyProperties( properties ); } );
    REQUIRE( SDL_SetPointerProperty( properties, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER,
                                     window.get() ) );
    REQUIRE( SDL_SetStringProperty( properties, SDL_PROP_RENDERER_CREATE_NAME_STRING, "gpu" ) );
    REQUIRE( SDL_SetPointerProperty( properties, SDL_PROP_RENDERER_CREATE_GPU_DEVICE_POINTER,
                                     device.get() ) );
    SDL_Renderer_Ptr candidate( SDL_CreateRendererWithProperties( properties ) );
    REQUIRE( candidate );
    REQUIRE( SDL_GetGPURendererDevice( candidate.get() ) == device.get() );
    candidate.reset();

    REQUIRE( SDL_SetBooleanProperty( properties, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_DXIL_BOOLEAN,
                                     true ) );

    SDL_Renderer_Ptr renderer( create_compatible_renderer( properties ) );
    REQUIRE( renderer );
    const std::string renderer_name = SDL_GetRendererName( renderer.get() );
    CAPTURE( renderer_name );
    REQUIRE( renderer_name == "gpu" );
    REQUIRE( SDL_GetGPURendererDevice( renderer.get() ) == device.get() );
    CHECK( std::string( SDL_GetStringProperty( properties,
                        SDL_PROP_RENDERER_CREATE_NAME_STRING, "" ) ) == "gpu" );
    CHECK( std::string( SDL_GetGPUDeviceDriver( device.get() ) ) == "direct3d12" );

    cata_shader::variant_pass variants( renderer.get() );
    REQUIRE( variants.ensure_probed() == cata_shader::probe_state::available );

    SDL_Texture_Ptr minimap( SDL_CreateTexture( renderer.get(), SDL_PIXELFORMAT_RGBA32,
                             SDL_TEXTUREACCESS_TARGET, 4, 4 ) );
    SDL_Texture_Ptr composite( SDL_CreateTexture( renderer.get(), SDL_PIXELFORMAT_RGBA32,
                               SDL_TEXTUREACCESS_TARGET, 4, 4 ) );
    REQUIRE( minimap );
    REQUIRE( composite );
    SDL_Surface_Ptr atlas_pixels( SDL_CreateSurface( 4, 4, SDL_PIXELFORMAT_RGBA32 ) );
    REQUIRE( atlas_pixels );
    REQUIRE( SDL_FillSurfaceRect( atlas_pixels.get(), nullptr,
                                  SDL_MapSurfaceRGBA( atlas_pixels.get(), 32, 96, 160, 255 ) ) );
    SDL_Texture_Ptr atlas( SDL_CreateTextureFromSurface( renderer.get(), atlas_pixels.get() ) );
    REQUIRE( atlas );
    SDL_Texture_Ptr lightmap( SDL_CreateTexture( renderer.get(), SDL_PIXELFORMAT_RGBA32,
                              SDL_TEXTUREACCESS_STATIC, smooth_lighting::lightmap_width,
                              smooth_lighting::lightmap_height ) );
    REQUIRE( lightmap );
    on_out_of_scope release_lit( [&variants] { variants.drop_lit(); } );
    const std::vector<smooth_lighting::lightmap_texel> light_pixels(
        smooth_lighting::lightmap_width * smooth_lighting::lightmap_height );
    REQUIRE( SDL_UpdateTexture( lightmap.get(), nullptr, light_pixels.data(),
                                smooth_lighting::lightmap_width * 4 ) );
    cata_shader::lit_frame light;
    light.lightmap = lightmap.get();
    REQUIRE( variants.begin_lit( light ).outcome == cata_shader::lit_begin_outcome::active );
    for( int frame = 0; frame < 128; ++frame ) {
        CAPTURE( frame );
        REQUIRE( variants.try_begin( cata_shader::variant_kind::NORMAL ) ==
                 cata_shader::variant_pass::begin_result::bound );
        for( int draw = 0; draw < 300; ++draw ) {
            REQUIRE( SDL_RenderTexture( renderer.get(), atlas.get(), nullptr, nullptr ) );
            if( draw < 299 ) {
                REQUIRE( SDL_FlushRenderer( renderer.get() ) );
            }
        }
        {
            scoped_render_target minimap_scope( renderer, minimap.get(), &variants );
            REQUIRE( minimap_scope.is_valid() );
            REQUIRE( SDL_SetRenderDrawColor( renderer.get(), 32, 96, 160, 255 ) );
            REQUIRE( SDL_RenderClear( renderer.get() ) );
            REQUIRE( minimap_scope.restore() );
        }
        {
            scoped_render_target composite_scope( renderer, composite.get(), &variants );
            REQUIRE( composite_scope.is_valid() );
            REQUIRE( SDL_RenderTexture( renderer.get(), minimap.get(), nullptr, nullptr ) );
            REQUIRE( composite_scope.restore() );
        }
        REQUIRE( SDL_RenderTexture( renderer.get(), composite.get(), nullptr, nullptr ) );
        REQUIRE( SDL_RenderPresent( renderer.get() ) );
    }
    REQUIRE( SDL_SetRenderTarget( renderer.get(), composite.get() ) );
    SDL_Surface_Ptr pixels( SDL_RenderReadPixels( renderer.get(), nullptr ) );
    REQUIRE( pixels );
    Uint8 red = 0;
    Uint8 green = 0;
    Uint8 blue = 0;
    Uint8 alpha = 0;
    REQUIRE( SDL_ReadSurfacePixel( pixels.get(), 0, 0, &red, &green, &blue, &alpha ) );
    CHECK( red == 32 );
    CHECK( green == 96 );
    CHECK( blue == 160 );
    CHECK( alpha == 255 );
    REQUIRE( SDL_SetRenderTarget( renderer.get(), nullptr ) );
}

TEST_CASE( "game_renderer_wrapper_survives_backend_recreation_and_nested_targets",
           "[.][nogame][tiles][sdl3][renderer_backend]" )
{
    const std::string driver = GENERATE( "gpu", "direct3d11", "direct3d12", "opengl", "software" );
    CAPTURE( driver );
    REQUIRE( SDL_InitSubSystem( SDL_INIT_VIDEO ) );
    on_out_of_scope quit_video( [] { SDL_QuitSubSystem( SDL_INIT_VIDEO ); } );
    SDL_Window_Ptr window( SDL_CreateWindow( "renderer lifecycle regression", 32, 32,
                           SDL_WINDOW_HIDDEN ) );
    REQUIRE( window );
    for( int generation = 0; generation < 4; ++generation ) {
        CAPTURE( generation );
        SDL_Renderer_Ptr renderer = CreateRenderer( window, driver.c_str(),
                                    driver == "software", false );
        if( !renderer && generation == 0 ) {
            WARN( "Requested backend unavailable: " << SDL_GetError() );
            return;
        }
        REQUIRE( renderer );
        CHECK( std::string( SDL_GetRendererName( renderer.get() ) ) == driver );
        CHECK( SDL_GetRenderTarget( renderer.get() ) == nullptr );
        int vsync = -1;
        REQUIRE( SDL_GetRenderVSync( renderer.get(), &vsync ) );
        CHECK( vsync == 0 );
        const int extent = 4 + generation * 4;
        SDL_Texture_Ptr outer( SDL_CreateTexture( renderer.get(), SDL_PIXELFORMAT_RGBA32,
                               SDL_TEXTUREACCESS_TARGET, extent, extent ) );
        SDL_Texture_Ptr inner( SDL_CreateTexture( renderer.get(), SDL_PIXELFORMAT_RGBA32,
                               SDL_TEXTUREACCESS_TARGET, extent, extent ) );
        REQUIRE( outer );
        REQUIRE( inner );
        for( int frame = 0; frame < 64; ++frame ) {
            CAPTURE( frame );
            scoped_render_target outer_scope( renderer, outer.get() );
            REQUIRE( outer_scope.is_valid() );
            {
                scoped_render_target inner_scope( renderer, inner.get() );
                REQUIRE( inner_scope.is_valid() );
                REQUIRE( SDL_SetRenderDrawColor( renderer.get(), 32, 96, 160, 255 ) );
                REQUIRE( SDL_RenderClear( renderer.get() ) );
                REQUIRE( inner_scope.restore() );
                REQUIRE( inner_scope.restore() );
            }
            REQUIRE( SDL_GetRenderTarget( renderer.get() ) == outer.get() );
            REQUIRE( SDL_RenderTexture( renderer.get(), inner.get(), nullptr, nullptr ) );
            REQUIRE( outer_scope.restore() );
            REQUIRE( SDL_GetRenderTarget( renderer.get() ) == nullptr );
            REQUIRE( SDL_RenderTexture( renderer.get(), outer.get(), nullptr, nullptr ) );
            REQUIRE( SDL_RenderPresent( renderer.get() ) );
        }
        scoped_render_target readback_scope( renderer, outer.get() );
        REQUIRE( readback_scope.is_valid() );
        SDL_Surface_Ptr pixels( SDL_RenderReadPixels( renderer.get(), nullptr ) );
        REQUIRE( pixels );
        CHECK( pixels->w == extent );
        CHECK( pixels->h == extent );
        Uint8 red = 0;
        Uint8 green = 0;
        Uint8 blue = 0;
        Uint8 alpha = 0;
        REQUIRE( SDL_ReadSurfacePixel( pixels.get(), extent - 1, extent - 1,
                                       &red, &green, &blue, &alpha ) );
        CHECK( red == 32 );
        CHECK( green == 96 );
        CHECK( blue == 160 );
        CHECK( alpha == 255 );
        REQUIRE( readback_scope.restore() );
    }
}

#endif // _WIN32
#endif // TILES
