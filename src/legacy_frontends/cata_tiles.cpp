#if defined(TILES)
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <string>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/systems/translation.h"
#include "legacy_frontends/render3d/render3d.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "legacy_frontends/sdl/pixel_minimap.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"

cata_shader::variant_kind compute_variant_kind( lit_level ll, bool use_nv_tiles )
{
    if( ll == lit_level::MEMORIZED ) {
        return cata_shader::variant_kind::MEMORY;
    }
    if( use_nv_tiles ) {
        return ll == lit_level::LOW
               ? cata_shader::variant_kind::NIGHT
               : cata_shader::variant_kind::OVEREXPOSED;
    }
    if( ll == lit_level::LOW ) {
        return cata_shader::variant_kind::SHADOW;
    }
    return cata_shader::variant_kind::NORMAL;
}

formatted_text::formatted_text( const std::string &text, const int color,
                                const direction text_direction )
    : text( text ), color( color )
{
    switch( text_direction ) {
        case direction::NORTHWEST:
        case direction::WEST:
        case direction::SOUTHWEST:
            alignment = text_alignment::right;
            break;
        case direction::NORTH:
        case direction::CENTER:
        case direction::SOUTH:
            alignment = text_alignment::center;
            break;
        default:
            alignment = text_alignment::left;
            break;
    }
}

cata_tiles::cata_tiles( const SDL_Renderer_Ptr &renderer, const GeometryRenderer_Ptr &geometry,
                        tileset_cache &cache ) :
    renderer( renderer ),
    geometry( geometry ),
    cache( cache ),
    minimap( renderer, geometry )
{
    cata_assert( renderer );
    snapshot_producer_ = std::make_unique<render_world_snapshot_producer>();
    tile_height = 0;
    tile_width = 0;
    in_animation = false;
    do_draw_explosion = false;
    do_draw_custom_explosion = false;
    do_draw_bullet = false;
    do_draw_hit = false;
    do_draw_line = false;
    do_draw_cursor = false;
    do_draw_highlight = false;
    do_draw_weather = false;
    do_draw_sct = false;
    do_draw_zones = false;
    nv_goggles_activated = false;
    on_options_changed();
}

cata_tiles::~cata_tiles() = default;

void cata_tiles::on_options_changed()
{
    memory_map_mode = applied_tile_atlas_config().mode;
    pixel_minimap_settings settings;
    settings.mode =
        pixel_minimap_mode_from_string( get_option<std::string>( "PIXEL_MINIMAP_MODE" ) );
    settings.brightness = get_option<int>( "PIXEL_MINIMAP_BRIGHTNESS" );
    settings.beacon_size = get_option<int>( "PIXEL_MINIMAP_BEACON_SIZE" );
    settings.beacon_blink_interval = get_option<int>( "PIXEL_MINIMAP_BLINK" );
    settings.square_pixels = get_option<bool>( "PIXEL_MINIMAP_RATIO" );
    settings.scale_to_fit = get_option<bool>( "PIXEL_MINIMAP_SCALE_TO_FIT" );
    minimap->set_settings( settings );
}

void cata_tiles::init_draw_cursor( const tripoint_bub_ms &p, const std::optional<point> subtile )
{
    do_draw_cursor = true;
    cursors.emplace_back( p );
    if( subtile ) {
        cursor_subtiles[p] = *subtile;
    }
    // the 3D terrain view replaces cata_tiles::draw, so forward cursors to it
    render3d::push_cursor( p, false, subtile );
}

void cata_tiles::init_draw_highlight( const tripoint_bub_ms &p )
{
    do_draw_highlight = true;
    highlights.emplace_back( p );
    render3d::push_cursor( p, true );
}

bool cata_tiles::handle_render3d_zoom_action( const bool zoom_in )
{
    if( !get_option<bool>( "RENDER3D_EXPERIMENTAL" ) || !render3d::available() ) {
        return false;
    }
    if( zoom_in ) {
        render3d::toggle_same_level_only();
    } else {
        render3d::toggle_cursor_dither();
    }
    return true;
}

std::vector<options_manager::id_and_option> cata_tiles::build_renderer_list()
{
    std::vector<options_manager::id_and_option> renderer_names;
    std::vector<options_manager::id_and_option> default_renderer_names = {
#   if defined(_WIN32)
        { "direct3d", to_translation( "direct3d" ) },
#   endif
        { "software", to_translation( "software" ) },
        { "opengl", to_translation( "opengl" ) },
        { "opengles2", to_translation( "opengles2" ) },
    };
    const int numRenderDrivers = GetNumRenderDrivers();
    for( int ii = 0; ii < numRenderDrivers; ii++ ) {
        const char *name = GetRenderDriverName( ii );
        if( name == default_renderer_names.front().first ) {
            renderer_names.emplace( renderer_names.begin(), default_renderer_names.front() );
        } else {
            renderer_names.emplace_back( name, no_translation( name ) );
        }
    }
    DebugLog( D_INFO, DC_ALL ) << "SDL render devices: " << enumerate_as_string( renderer_names,
    []( const options_manager::id_and_option & iao ) {
        return iao.first;
    }, enumeration_conjunction::none );
    return renderer_names.empty() ? default_renderer_names : renderer_names;
}

std::vector<options_manager::id_and_option> cata_tiles::build_display_list()
{
    std::vector<options_manager::id_and_option> display_names;
    std::vector<options_manager::id_and_option> default_display_names = {
        { "0", to_translation( "Display 0" ) }
    };
    const int numdisplays = GetNumVideoDisplays();
    display_names.reserve( numdisplays );
    for( int i = 0; i < numdisplays; i++ ) {
        display_names.emplace_back( std::to_string( i ),
                                    no_translation( GetDisplayName( i ) ) );
    }
    return display_names.empty() ? default_display_names : display_names;
}

#endif // TILES
