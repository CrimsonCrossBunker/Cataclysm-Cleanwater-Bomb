#if defined(TILES)
#include "cata_tiles.h"
#include "sprite_submission.h"
#include "sprite_command_frame.h"
#include "draw_cache_rebuild_guard.h"
#include "tile_layer_capture.h"
#include "dynamic_tile_capture.h"
#include "creature_render_view.h"
#include "tile_lookup.h"
#include "tile_preparation.h"
#include "view_snapshot.h"
#include "tileset_loader.h"
#include "uistate.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>

#include "action.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_small_literal_vector.h"
#include "cata_scope_helpers.h"
#include "cata_path.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "character_id.h"
#include "clzones.h"
#include "colony.h"
#include "color_grading_mask.h"
#include "color.h"
#include "creature_tracker.h"
#include "cursesdef.h"
#include "cursesport.h"
#include "debug.h"
#include "dialogue.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion_light.h"
#include "field.h"
#include "field_type.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "sdl_gamepad.h"
#include "item.h"
#include "item_factory.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "level_cache.h"
#include "lightmap.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_extras.h"
#include "map_memory.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "north_america_elevation.h"
#include "maptile_fwd.h"
#include "mdarray.h"
#include "mod_tileset.h"
#include "monster.h"
#include "monstergenerator.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "npc_attack.h"
#include "omdata.h"
#include "output.h"
#include "overlay_ordering.h"
#include "overmap.h"
#include "pixel_minimap.h"
#include "profiling.h"
#include "render3d.h"
#include "scent_map.h"
#include "screen_shake.h"
#include "sdl_renderer_recovery.h"
#include "sdl_utils.h"
#include "path_info.h"
#include "sdl_wrappers.h"
#include "sdltiles.h"
#include "shockwave.h"
#include "smooth_lighting.h"
#include "sounds.h"
#include "sprite_geometry.h"
#include "sprite_variation.h"
#include "string_formatter.h"
#include "submap.h"
#include "tile_tint.h"
#include "tileray.h"
#include "translation.h"
#include "trap.h"
#include "type_id.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_part_location.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_type.h"
#include "weighted_list.h"


static const itype_id itype_corpse( "corpse" );


static const trap_str_id tr_unfinished_construction( "tr_unfinished_construction" );

static const vpart_location_id vpart_location_center( "center" );

// Iterating a vehicle's "structure" parts yields one part per occupied square, so the vehicle
// preview draws exactly one sprite per tile (the same basis the ASCII display_veh() uses).
static const vpart_location_id vpart_location_structure( "structure" );

static const std::string ITEM_HIGHLIGHT( "highlight_item" );
static const std::string ZOMBIE_REVIVAL_INDICATOR( "zombie_revival_indicator" );

static const std::string empty_string;
static const std::array<std::string, 17> TILE_CATEGORY_IDS = {{
        "", // TILE_CATEGORY::NONE,
        "vehicle_part", // TILE_CATEGORY::VEHICLE_PART,
        "terrain", // TILE_CATEGORY::TERRAIN,
        "item", // TILE_CATEGORY::ITEM,
        "furniture", // TILE_CATEGORY::FURNITURE,
        "trap", // TILE_CATEGORY::TRAP,
        "field", // TILE_CATEGORY::FIELD,
        "lighting", // TILE_CATEGORY::LIGHTING,
        "monster", // TILE_CATEGORY::MONSTER,
        "bullet", // TILE_CATEGORY::BULLET,
        "hit_entity", // TILE_CATEGORY::HIT_ENTITY,
        "weather", // TILE_CATEGORY::WEATHER,
        "overmap_terrain", // TILE_CATEGORY::OVERMAP_TERRAIN
        "overmap_vision_level", // TILE_CATEGORY::OVERMAP_VISION_LEVEL
        "overmap_weather", // TILE_CATEGORY::OVERMAP_WEATHER
        "map_extra", // TILE_CATEGORY::MAP_EXTRA
        "overmap_note", // TILE_CATEGORY::OVERMAP_NOTE
    }
};

static_assert( TILE_CATEGORY_IDS.size() == static_cast<size_t>( TILE_CATEGORY::last ),
               "TILE_CATEGORY_IDS must match list of TILE_CATEGORY values" );

namespace
{

std::string get_ascii_tile_id( const uint32_t sym, const int FG, const int BG )
{
    return std::string( { 'A', 'S', 'C', 'I', 'I', '_', static_cast<char>( sym ),
                          static_cast<char>( FG ), static_cast<char>( BG )
                        } );
}

pixel_minimap_mode pixel_minimap_mode_from_string( const std::string &mode )
{
    if( mode == "solid" ) {
        return pixel_minimap_mode::solid;
    } else if( mode == "squares" ) {
        return pixel_minimap_mode::squares;
    } else if( mode == "dots" ) {
        return pixel_minimap_mode::dots;
    }

    debugmsg( "Unsupported pixel minimap mode \"" + mode + "\"." );
    return pixel_minimap_mode::solid;
}

// Generic function for hashing points. Untype them to use them.
auto simple_point_hash = []( const point &p )
{
    return p.x + p.y * 65536;
};

const tile_type *find_direct_vpart_tile( const tileset &ts, const std::string &prefix_id,
        const std::string &variant )
{
    if( !variant.empty() ) {
        std::string chunk = variant;
        while( !chunk.empty() ) {
            std::string id = prefix_id;
            id += '_';
            id += chunk;
            if( const tile_type *tt = ts.find_tile_type( id ) ) {
                return tt;
            }
            const size_t underscore = chunk.rfind( '_' );
            if( underscore == std::string::npos ) {
                break;
            }
            chunk.erase( underscore );
        }
    }
    return ts.find_tile_type( prefix_id );
}

bool has_direct_vpart_tile( const tileset &ts, const std::string &prefix_id,
                            const std::string &variant )
{
    return find_direct_vpart_tile( ts, prefix_id, variant ) != nullptr;
}

std::optional<std::string> find_direct_vpart_subtile( const tileset &ts,
        const std::string &prefix_id,
        const std::string &variant, const std::string &subtile_name )
{
    const auto matches = [&ts, &subtile_name]( const std::string & id ) {
        const tile_type *tt = ts.find_tile_type( id );
        return tt && std::find( tt->available_subtiles.begin(), tt->available_subtiles.end(),
                                subtile_name ) != tt->available_subtiles.end();
    };
    std::string chunk = variant;
    while( !chunk.empty() ) {
        std::string id = prefix_id;
        id += '_';
        id += chunk;
        if( matches( id ) ) {
            return id;
        }
        const size_t underscore = chunk.rfind( '_' );
        if( underscore == std::string::npos ) {
            break;
        }
        chunk.erase( underscore );
    }
    return matches( prefix_id ) ? std::optional<std::string>( prefix_id ) : std::nullopt;
}

} // namespace

// Translate (lit_level, use_night_vision_tiles) to the variant_kind enum the
// GPU shader path consumes. Mirrors the atlas-variant branch in
// draw_sprite_at; keep them in lockstep when one moves.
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

static int msgtype_to_tilecolor( const game_message_type type, const bool bOldMsg )
{
    const int iBold = bOldMsg ? 0 : 8;

    switch( type ) {
        case m_good:
            return iBold + catacurses::green;
        case m_bad:
            return iBold + catacurses::red;
        case m_mixed:
        case m_headshot:
            return iBold + catacurses::magenta;
        case m_neutral:
            return iBold + catacurses::white;
        case m_warning:
        case m_critical:
            return iBold + catacurses::yellow;
        case m_info:
        case m_grazing:
            return iBold + catacurses::blue;
        default:
            break;
    }

    return -1;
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

void tileset::clear()
{
    tile_values.clear();
    shadow_tile_values.clear();
    night_tile_values.clear();
    overexposed_tile_values.clear();
    memory_tile_values.clear();
    silhouette_tile_values.clear();
    tinted_tile_values.clear();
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
}

uint64_t compute_tileset_filter_fingerprint( const std::string &memory_map_mode )
{
    auto mix = []( uint64_t &h, uint64_t v ) {
        h ^= v + 0x9e3779b97f4a7c15ULL + ( h << 6 ) + ( h >> 2 );
    };
    uint64_t h = 0;
    // SCALING_MODE is stamped onto every texture at CreateTexture time via
    // the SDL default scale quality.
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
    } else if( res.default_tile ) { // can skip this check, but just in case
        return tile_lookup_res( iter->first, *res.default_tile );
    }
    debugmsg( "empty record found in `tile_ids_by_season` for key: %s", id );
    return std::nullopt;
}

tile_type &tileset::create_tile_type( const std::string &id, tile_type &&new_tile_type )
{
    // Must overwrite existing tile
    // TODO: c++17 - replace [] + find() with insert_or_assign()
    tile_ids[id] = std::move( new_tile_type );
    auto inserted = tile_ids.find( id );

    const std::string &inserted_id = inserted->first;
    tile_type &inserted_tile = inserted->second;

    // populate cache by season
    constexpr size_t suffix_len = 15;
    // NOLINTNEXTLINE(cata-use-mdarray,modernize-avoid-c-arrays)
    constexpr char season_suffix[NUM_SEASONS][suffix_len] = {
        "_season_spring", "_season_summer", "_season_autumn", "_season_winter"
    };
    bool has_season_suffix = false;
    for( int i = 0; i < NUM_SEASONS; i++ ) {
        if( string_ends_with( id, season_suffix[i] ) ) {
            has_season_suffix = true;
            // key is id without _season suffix
            season_tile_value &value = tile_ids_by_season[i][id.substr( 0,
                                       id.size() - strlen( season_suffix[i] ) )];
            // value stores reference to string id with _season suffix
            value.season_tile = tile_lookup_res( inserted_id, inserted_tile );
            break;
        }
    }
    // tile doesn't have _season suffix, add it as "default" into all four seasons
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
        // The drain is about to destroy the renderer; release the quarantined
        // handles without SDL_DestroyTexture.
        quarantine.abandon_pre_lost_renderer();
    } else if( interrupt == atlas_upload_interrupt::shader_boundary_lost ) {
        // boundary undefined, so renderer will be replaced: release quarantined
        // handles without SDL_DestroyTexture, queue loss
        quarantine.abandon_pre_lost_renderer();
        renderer_coordinator.request_recovery( renderer_recovery_severity::device_lost );
    } else if( interrupt == atlas_upload_interrupt::paused ) {
        // Wait out the background; the foreground event queues the rebuild.
        pump_until_renderer_foreground();
    }
    drain_renderer_recovery();
    const bool recovered = renderer_coordinator.state() == renderer_recovery_state::ready;
    if( !quarantine.empty() ) {
        // Destroy on the live renderer only when the drain left it healthy and the
        // instance is unchanged (a reset the renderer survived). A bumped instance
        // or unfinished recovery means the origin renderer is gone -- abandon,
        // since a loss teardown can destroy it before the instance bumps.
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
    // Skip the reload only when the same tileset is already bound against the
    // Renderer, filter and Platform sprite-sheet generations must all match.
    if( tileset_ptr && tileset_ptr->get_tileset_id() == tileset_id && !force
        && tileset_ptr->get_renderer_instance_generation_at_upload() == gens.instance
        && tileset_ptr->get_gpu_textures_generation_at_upload() == gens.textures
        && !platform_sprite_sheets_changed
        && tileset_ptr->get_memory_map_mode_at_upload() == memory_map_mode
        && tileset_ptr->get_filter_fingerprint_at_upload()
        == compute_tileset_filter_fingerprint( memory_map_mode ) ) {
        return;
    }
    // Snapshot the global mutation-overlay ordering before the candidate parse
    // rewrites it: the ordering must match the bound tileset, so restore it if
    // the load aborts without publishing a new one.
    const std::map<std::string, int> overlay_ordering_snapshot = tileset_mutation_overlay_ordering;
    // TODO: move into clear or somewhere else.
    // reset the overlay ordering from the previous loaded tileset
    tileset_mutation_overlay_ordering.clear();

    // A reset/loss/pause mid-upload aborts the load and quarantines the partial
    // candidate; the live tileset stays bound. Drain outside the upload scope
    // (drains are refused while it owns candidate textures), dispose the
    // quarantine against the resulting renderer, and retry until the upload lands.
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
            // Gate drains across the upload (see atlas_upload_scope). A precheck
            // does no GPU upload, so it is neither gated nor polled.
            atlas_upload_scope upload_guard( !precheck );
            loaded = cache.load_tileset( tileset_id, renderer, precheck,
                                         force || platform_sprite_sheets_changed, pump_events, terrain,
                                         memory_map_mode, gens.instance, gens.textures,
                                         precheck ? atlas_upload_poll{} : poll,
                                         precheck ? nullptr : &quarantine, &interrupt );
        }
        if( interrupt == atlas_upload_interrupt::none ) {
            tileset_ptr = loaded;
            platform_sprite_sheet_generation_at_load = current_platform_sprite_sheet_generation;
            published = true;
            break;
        }
        // Recover the renderer and dispose the quarantined candidate; stop when
        // the drain could not ready it rather than spinning on a failed recovery.
        if( !service_mode2_upload_interrupt( interrupt, quarantine, instance_before ) ) {
            break;
        }
        gens = renderer_coordinator.texture_generations();
    }

    if( !published ) {
        // The load aborted with the previous tileset still bound; restore the
        // overlay ordering that matched it.
        tileset_mutation_overlay_ordering = overlay_ordering_snapshot;
    }

    set_draw_scale( 16 );

    // Precalculate fog transparency
    // On isometric tilesets, fog intensity scales with zlevel_height in tile_config.json
    fog_alpha = is_isometric() ? std::min( std::max( int( 255.0f - 255.0f * pow( 155.0f / 255.0f,
                                           zlevel_height / 100.0f ) ), 40 ), 150 ) : 100;

    if( !precheck && published ) {
        // Service any recovery queued during the now-published upload. An
        // aborted load already drained inside service_mode2_upload_interrupt and
        // left recovery for the next outer boundary, so do not redrain here.
        drain_renderer_recovery();
    }
}

void cata_tiles::reinit()
{
    set_draw_scale( 16 );
    // A tileset reload / renderer recovery invalidates any in-flight present-time
    // overlay: the pixel geometry it published was computed against the old tile
    // metrics and scroll. Drop the async explosion lights and their shockwaves so a
    // stale ring/light doesn't paint onto the rebuilt scene, and clear any shake.
    void_explosion_light();
    clear_screen_shake();
    void_bullet_anim();
    // Wrap so the clear lands on display_buffer rather than the null idle target.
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
    const int mult = tileset_ptr->get_tile_pixelscale() * scale;
    const int div = 16;
    tile_width = tileset_ptr->get_tile_width() * mult / div;
    tile_height = tileset_ptr->get_tile_height() * mult / div;
    max_tile_extent = tileset_ptr->get_max_tile_extent();
    // Rounding down because the extent may be negative
    max_tile_extent.p_min.x = divide_round_down( max_tile_extent.p_min.x * mult, div );
    max_tile_extent.p_min.y = divide_round_down( max_tile_extent.p_min.y * mult, div );
    max_tile_extent.p_max.x = divide_round_down( max_tile_extent.p_max.x * mult, div );
    max_tile_extent.p_max.y = divide_round_down( max_tile_extent.p_max.y * mult, div );
    zlevel_height = tileset_ptr->get_zlevel_height();
}

static std::map<tripoint_bub_ms, int> display_npc_attack_potential()
{
    avatar &you = get_avatar();
    npc avatar_as_npc;
    std::ostringstream os;
    JsonOut jsout( os );
    jsout.write( you );
    JsonValue jsin = json_loader::from_string( os.str() );
    jsin.read( avatar_as_npc );
    avatar_as_npc.regen_ai_cache();
    avatar_as_npc.evaluate_best_attack( nullptr );
    std::map<tripoint_bub_ms, int> effectiveness_map;
    std::vector<npc_attack_rating> effectiveness =
        avatar_as_npc.get_current_attack()->all_evaluations( avatar_as_npc, nullptr );
    for( const npc_attack_rating &effectiveness_at_point : effectiveness ) {
        if( !effectiveness_at_point.value() ) {
            continue;
        }
        effectiveness_map[effectiveness_at_point.target()] = *effectiveness_at_point.value();
    }
    return effectiveness_map;
}

// The environment override remains available for controlled comparisons.
// Read the user option each frame so toggling it does not require a restart.
static bool tint_overlay_disabled()
{
    static const bool disabled = std::getenv( "CATA_DISABLE_TINT_OVERLAY" ) != nullptr;
    return disabled || !get_option<bool>( "COLORED_LIGHTING" );
}

// NOLINTNEXTLINE(readability-function-size)
void cata_tiles::draw( const point &dest, const tripoint_bub_ms &center, int width, int height,
                       std::multimap<point, formatted_text> &overlay_strings,
                       color_block_overlay_container &color_blocks )
{
    display_buffer_draw_scope draw_scope;
    if( display_buffer_scope_is_invalid() || !g ) {
        return;
    }
    CATA_PROFILE_SCOPE_NAMED( "tiles.draw" );
    tileset_ptr->trim_tinted_tiles();
    std::optional<int> invalid_silhouette_sprite;

    // Prevent divide-by-zero if no tile width/height specified
    if( tile_width == 0 || tile_height == 0 ) {
        return;
    }

    has_animated_tiles_ = false;

    // Borrowed row/tint pointers belong to this draw scope. Restore an
    // enclosing owner scope on return or exception; subsequent direct UI
    // draws must not retain bindings to this frame's local row sidecars.
    restore_on_out_of_scope restore_tile_binding( m_cur_tile );
    restore_on_out_of_scope restore_bounds_binding( m_cur_bounds );
    restore_on_out_of_scope restore_tint_binding( m_cur_tint_sprites );
    m_cur_tile = nullptr;
    m_cur_bounds = nullptr;
    m_cur_tint_sprites = nullptr;

    // Advance all real-time transient effects (explosion lights, bullet
    // tracers, creature glides, SCT labels, highlights, screen shake)
    // by the elapsed wall-clock time before drawing so every sprite
    // reflects the current frame.
    advance_all_transient_effects();

    tile_lookup_frame lookup( tileset_ptr, season_of_year( calendar::turn ), true,
                              foliage_season_of_year( calendar::turn ) );
    restore_on_out_of_scope restore_lookup( lookup_frame_ );
    lookup_frame_ = &lookup;
    sprite_command_frame command_frame( tileset_ptr );
    restore_on_out_of_scope restore_commands( command_frame_ );
    command_frame_ = &command_frame;

    {
        //set clipping to prevent drawing over stuff we shouldn't
        SDL_Rect clipRect = {dest.x, dest.y, width, height};
        RenderSetClipRect( renderer, &clipRect );

        // sprite shader can still be bound if the previous frame-end flush failed
        flush_sprite_shader_for_untextured_draw();
        //fill render area with opaque black to prevent artifacts where no new pixels are drawn.
        //alpha must be 255: the color-modulated geometry backend composites via a BLEND texture,
        //so an alpha-0 fill would be a no-op and leave the persistent display_buffer uncleared.
        geometry->rect( renderer, clipRect, SDL_Color{ 0, 0, 0, 255 } );
    }

    const point s = get_window_base_tile_counts( point( width, height ) );

    init_light();
    map &here = get_map();
    tile_layer_view layer_capture{ std::string{}, TILE_CATEGORY::NONE, std::string{}, center,
                                   0, 0, lit_level::LIT, false, here.get_abs( center ) };
    restore_on_out_of_scope restore_layer_capture( layer_capture_ );
    layer_capture_ = &layer_capture;
    const visibility_variables &cache = here.get_visibility_variables_cache();

    o = is_isometric() ? center.xy().raw() : center.xy().raw() - point( POSX, POSY );

    op = dest;
    screentile_width = s.x;
    screentile_height = s.y;
    CATA_PROFILE_PLOT( "tiles.tile_width_px", static_cast<int64_t>( tile_width ) );
    CATA_PROFILE_PLOT( "tiles.viewport_slots",
                       static_cast<int64_t>( s.x ) * static_cast<int64_t>( s.y ) );

    const int num_ranges = is_isometric() ? 1 + get_map().observer_z_range( get_avatar() ) : 1;
    std::vector<half_open_rectangle<point>> z_any_tile_range( num_ranges );
    for( int z = 0; z < num_ranges; ++z ) {
        z_any_tile_range[z] = get_window_any_tile_range( { width, height }, -z );
    }
    const half_open_rectangle<point> &top_any_tile_range = z_any_tile_range[0];
    const half_open_rectangle<point> &bottom_any_tile_range = z_any_tile_range[num_ranges - 1];
    cata_assert( top_any_tile_range.p_min.x == bottom_any_tile_range.p_min.x );
    cata_assert( top_any_tile_range.p_max.x == bottom_any_tile_range.p_max.x );
    cata_assert( top_any_tile_range.p_min.y >= bottom_any_tile_range.p_min.y );
    cata_assert( top_any_tile_range.p_max.y >= bottom_any_tile_range.p_max.y );
    const int min_col = top_any_tile_range.p_min.x;
    const int max_col = top_any_tile_range.p_max.x;
    const int min_row = bottom_any_tile_range.p_min.y;
    const int max_row = top_any_tile_range.p_max.y;

    avatar &you = get_avatar();
    //limit the render area to maximum view range (121x121 square centered on player)
    const tripoint_bub_ms you_pos = here.observer_position( you );
    const point min_visible( you_pos.x() % SEEX, you_pos.y() % SEEY );
    const point max_visible( ( you_pos.x() % SEEX ) + ( MAPSIZE - 1 ) * SEEX,
                             ( you_pos.y() % SEEY ) + ( MAPSIZE - 1 ) * SEEY );
    const int draw_min_z = std::max( you_pos.z() - here.observer_z_range( you ), here.min_z() );

    // Map memory should be at least the size of the view range
    // so that new tiles can be memorized, and at least the size of the display
    // since at farthest zoom displayed area may be bigger than view range.
    point min_mm_reg = min_visible;
    point max_mm_reg = max_visible;
    // map tiles the screen shows, over every z level drawn; the view range
    // when the screen corners fall off the map
    point screen_min = min_visible;
    point screen_max = max_visible;
    if( is_isometric() ) {
        std::optional<point> northmost = tile_to_player( { min_col, min_row } );
        if( !northmost.has_value() ) {
            northmost = tile_to_player( { min_col + 1, min_row } );
        }
        std::optional<point> southmost = tile_to_player( { max_col, max_row } );
        if( !southmost.has_value() ) {
            southmost = tile_to_player( { max_col - 1, max_row } );
        }
        std::optional<point> westmost = tile_to_player( { min_col, max_row } );
        if( !westmost.has_value() ) {
            westmost = tile_to_player( { min_col + 1, max_row } );
        }
        std::optional<point> eastmost = tile_to_player( { max_col, min_row } );
        if( !eastmost.has_value() ) {
            eastmost = tile_to_player( { max_col - 1, min_row } );
        }
        if( northmost.has_value() && southmost.has_value()
            && westmost.has_value() && eastmost.has_value() ) {
            min_mm_reg = point( std::min( min_mm_reg.x, westmost->x ),
                                std::min( min_mm_reg.y, northmost->y ) );
            max_mm_reg = point( std::max( max_mm_reg.x, eastmost->x ),
                                std::max( max_mm_reg.y, southmost->y ) );
            screen_min = point( westmost->x, northmost->y );
            screen_max = point( eastmost->x, southmost->y );
        }
    } else {
        std::optional<point> northwest = tile_to_player( { min_col, min_row } );
        std::optional<point> southeast = tile_to_player( { max_col, max_row } );
        if( northwest.has_value() && southeast.has_value() ) {
            screen_min = *northwest;
            screen_max = *southeast;
            min_mm_reg = point( std::min( min_mm_reg.x, northwest->x ),
                                std::min( min_mm_reg.y, northwest->y ) );
            max_mm_reg = point( std::max( max_mm_reg.x, southeast->x ),
                                std::max( max_mm_reg.y, southeast->y ) );
        }
    }

    draw_cache_state_.observe( here, you.getID() );

    // Invalidate this view when its viewport changes.
    point_rel_ms top_left( min_col, min_row );
    point_rel_ms bottom_right( max_col, max_row );
    const bool underwater_view = you.is_underwater();
    if( top_left != prev_top_left_ || bottom_right != prev_bottom_right_ || o != prev_o_ ||
        underwater_view != prev_underwater_ ) {
        set_draw_cache_dirty();
    }
    prev_top_left_ = top_left;
    prev_bottom_right_ = bottom_right;
    prev_o_ = o;
    prev_underwater_ = underwater_view;

    {
        CATA_PROFILE_SCOPE_NAMED( "tiles.map_memory_prepare" );
        you.prepare_map_memory_region(
            here.get_abs( tripoint_bub_ms( min_mm_reg.x, min_mm_reg.y, center.z() ) ),
            here.get_abs( tripoint_bub_ms( max_mm_reg.x, max_mm_reg.y, center.z() ) )
        );
    }

    //set up a default tile for the edges outside the render area
    visibility_type offscreen_type = visibility_type::HIDDEN;
    if( cache.u_is_boomered ) {
        offscreen_type = visibility_type::BOOMER_DARK;
    }

    //retrieve night vision goggle status once per draw
    auto vision_cache = you.get_vision_modes();
    nv_goggles_activated = vision_cache[NV_GOGGLES];

    // check that the creature for which we'll draw the visibility map is still alive at that point
    if( g->display_overlay_state( ACTION_DISPLAY_VISIBILITY ) &&
        g->displaying_visibility_creature ) {
        const Creature *creature = g->displaying_visibility_creature;
        const auto is_same_creature_predicate = [&creature]( const Creature & c ) {
            return creature == &c;
        };
        if( g->get_creature_if( is_same_creature_predicate ) == nullptr )  {
            g->displaying_visibility_creature = nullptr;
        }
    }
    const point half_tile( tile_width / 2, 0 );
    const point quarter_tile( tile_width / 4, tile_height / 4 );
    const auto apply_visible = [&]( const tripoint_bub_ms & np, const level_cache & ch, map & here ) {
        return np.y() < min_visible.y || np.y() > max_visible.y ||
               np.x() < min_visible.x || np.x() > max_visible.x ||
               would_apply_vision_effects( here.get_visibility( ch.visibility_cache[np.x()][np.y()],
                                           cache ) );
    };
    std::map<tripoint_bub_ms, int> npc_attack_rating_map;
    int max_npc_effectiveness = 0;
    if( g->display_overlay_state( ACTION_DISPLAY_NPC_ATTACK_POTENTIAL ) ) {
        npc_attack_rating_map = display_npc_attack_potential();
        for( const std::pair<const tripoint_bub_ms, int> &pair : npc_attack_rating_map ) {
            max_npc_effectiveness = std::max( pair.second, max_npc_effectiveness );
        }
    }

    if( draw_cache_state_.dirty ) {
        CATA_PROFILE_SCOPE_NAMED( "tiles.draw_cache_rebuild" );
        draw_cache_rebuild_guard cache_rebuild( draw_cache_state_.dirty );
        // overlay_strings and color_blocks are generated with draw_points and thus are cleared together
        // Soft clear: keep the per-z/per-row buffers and each row's vector capacity
        // so the per-move rebuild reuses last frame's buffers instead of freeing and
        // reallocating every step. Freeing here was the dominant movement-time cost
        // (profiled: std::map _Erase_tree + vector reserve/realloc churn). All access
        // is via operator[], so leftover empty rows are indistinguishable from absent.
        draw_points_cache_.tiles.soft_clear();
        draw_points_cache_.tiles.set_first_z( here.min_z() );
        overlay_strings_cache_.clear();
        color_blocks_cache_ = {};

        // Populate view_snapshot metadata. The region is parameterised
        // explicitly (observer + viewport) so a non-avatar observer or a
        // different viewport region can produce its own snapshot later
        // without changing any rendering code.
        // origin.z = draw_min_z (bottom z-level of the viewport),
        // observer_z = centre z-level of the viewport (avatar's current z).
        draw_points_cache_.origin = here.get_abs(
                                        tripoint_bub_ms( min_visible.x, min_visible.y, draw_min_z ) );
        draw_points_cache_.observer_z = center.z();
        draw_points_cache_.size = point( max_col - min_col, max_row - min_row );
        draw_points_cache_.observer = you.getID();

        // Monotonic generation counter: bumped once per snapshot rebuild
        // (dirty gate), not per render frame. This is local to this view;
        // it is not a simulation tick or a network replication version.
        draw_points_cache_.generation++;

        if( g->display_overlay_state( ACTION_DISPLAY_VEHICLE_AI ) ) {
            for( const wrapped_vehicle &elem : here.get_vehicles() ) {
                const vehicle &veh = *elem.v;
                const point_bub_ms veh_pos = veh.pos_bub( here ).xy();
                for( const auto &overlay_data : veh.get_debug_overlay_data() ) {
                    const point_bub_ms pt = veh_pos + std::get<0>( overlay_data );
                    const int color = std::get<1>( overlay_data );
                    const std::string &text = std::get<2>( overlay_data );
                    overlay_strings.emplace( player_to_screen( pt ),
                                             formatted_text( text, color,
                                                     text_alignment::left ) );
                }
            }
        }

        // Generate new draw points
        creature_tracker &creatures = get_creature_tracker();
        std::vector<const level_cache *> draw_levels;
        for( int zlevel = center.z(); zlevel >= draw_min_z; --zlevel ) {
            draw_levels.push_back( &here.access_cache( zlevel ) );
        }
        for( int row = min_row; row < max_row; ++row ) {
            for( int col = min_col; col < max_col; col ++ ) {
                const std::optional<point> temp = tile_to_player( { col, row } );
                if( !temp.has_value() ) {
                    continue;
                }
                const point map_pos = *temp;
                const bool outside_view = map_pos.y < min_visible.y || map_pos.y > max_visible.y ||
                                          map_pos.x < min_visible.x || map_pos.x > max_visible.x;
                for( int zlevel = center.z(); zlevel >= draw_min_z; --zlevel ) {
                    const tripoint_bub_ms pos( point_bub_ms( *temp ), zlevel );
                    const bool is_center_z = zlevel == center.z();
                    const level_cache &ch2 = *draw_levels[center.z() - zlevel];

                    // light level is used for choosing between grayscale filter and normal lit tiles.
                    lit_level ll;
                    // invisible to normal eyes
                    std::array<bool, 5> invisible;
                    invisible[0] = false;

                    if( outside_view ) {
                        if( you.has_memory_at( here.get_abs( pos ) ) ) {
                            ll = lit_level::MEMORIZED;
                            invisible[0] = true;
                        } else if( has_draw_override( pos ) ) {
                            ll = lit_level::DARK;
                            invisible[0] = true;
                        } else {
                            if( would_apply_vision_effects( offscreen_type ) ) {
                                draw_points_cache_.tiles[zlevel][row].emplace_back( tile_render_info::tile_view_data{ pos },
                                        tile_render_info::tile_render_scratch{},
                                        tile_render_info::vision_effect{ offscreen_type } );
                            }
                            break;
                        }
                    } else {
                        ll = ch2.visibility_cache[map_pos.x][map_pos.y];
                    }

                    if( is_center_z ) {
                        // Add scent value to the overlay_strings list for every visible tile when
                        // displaying scent
                        if( g->display_overlay_state( ACTION_DISPLAY_SCENT ) && !invisible[0] ) {
                            const int scent_value = get_scent().get( pos );
                            if( scent_value > 0 ) {
                                overlay_strings_cache_.emplace( player_to_screen( point_bub_ms( map_pos ) ) + half_tile,
                                                                formatted_text( std::to_string( scent_value ),
                                                                        8 + catacurses::yellow, direction::NORTH ) );
                            }
                        }

                        // Add scent type to the overlay_strings list for every visible tile when
                        // displaying scent
                        if( g->display_overlay_state( ACTION_DISPLAY_SCENT_TYPE ) && !invisible[0] ) {
                            const scenttype_id scent_type = get_scent().get_type( pos );
                            if( !scent_type.is_empty() ) {
                                overlay_strings_cache_.emplace( player_to_screen( point_bub_ms( map_pos ) ) + half_tile,
                                                                formatted_text( scent_type.c_str(),
                                                                        8 + catacurses::yellow, direction::NORTH ) );
                            }
                        }

                        if( g->display_overlay_state( ACTION_DISPLAY_RADIATION ) ) {
                            const auto rad_override = radiation_override.find( pos );
                            const bool rad_overridden = rad_override != radiation_override.end();
                            if( rad_overridden || !invisible[0] ) {
                                const int rad_value = rad_overridden ? rad_override->second :
                                                      here.get_radiation( pos );
                                catacurses::base_color col;
                                if( rad_value > 0 ) {
                                    col = catacurses::green;
                                } else {
                                    col = catacurses::cyan;
                                }
                                overlay_strings_cache_.emplace( player_to_screen( point_bub_ms( map_pos ) ) + half_tile,
                                                                formatted_text( std::to_string( rad_value ),
                                                                        8 + col, direction::NORTH ) );
                            }
                        }

                        if( g->display_overlay_state( ACTION_DISPLAY_NPC_ATTACK_POTENTIAL ) ) {
                            if( npc_attack_rating_map.count( pos ) ) {
                                const int val = npc_attack_rating_map.at( pos );
                                short color;
                                if( val <= 0 ) {
                                    color = catacurses::red;
                                } else if( val == max_npc_effectiveness ) {
                                    color = catacurses::cyan;
                                } else {
                                    color = catacurses::white;
                                }
                                overlay_strings_cache_.emplace( player_to_screen( point_bub_ms( map_pos ) ) + half_tile,
                                                                formatted_text( std::to_string( val ), color,
                                                                        direction::NORTH ) );
                            }
                        }

                        // Add temperature value to the overlay_strings list for every visible tile when
                        // displaying temperature
                        if( g->display_overlay_state( ACTION_DISPLAY_TEMPERATURE ) && !invisible[0] ) {
                            const units::temperature temp_value = get_weather().get_temperature( pos );
                            const float celsius_temp_value = units::to_celsius( temp_value );
                            short color;
                            const short bold = 8;
                            if( celsius_temp_value > 40 ) {
                                color = catacurses::red;
                            } else if( celsius_temp_value > 25 ) {
                                color = catacurses::yellow + bold;
                            } else if( celsius_temp_value > 10 ) {
                                color = catacurses::green + bold;
                            } else if( celsius_temp_value > 0 ) {
                                color = catacurses::white + bold;
                            } else if( celsius_temp_value > -10 ) {
                                color = catacurses::cyan + bold;
                            } else {
                                color = catacurses::blue + bold;
                            }

                            std::string temp_str;
                            if( get_option<std::string>( "USE_CELSIUS" ) == "celsius" ) {
                                temp_str = string_format( "%.0f", celsius_temp_value );
                            } else if( get_option<std::string>( "USE_CELSIUS" ) == "kelvin" ) {
                                temp_str = string_format( "%.0f", units::to_kelvin( temp_value ) );
                            } else {
                                temp_str = string_format( "%.0f", units::to_fahrenheit( temp_value ) );
                            }
                            overlay_strings_cache_.emplace( player_to_screen( point_bub_ms( map_pos ) ),
                                                            formatted_text( temp_str, color,
                                                                    text_alignment::left ) );
                        }

                        if( g->display_overlay_state( ACTION_DISPLAY_SNOW_DEPTH ) && !invisible[0] ) {
                            const double snow_mm = get_weather().get_snow_depth_mm(
                                                       project_to<coords::omt>( here.get_abs( pos ) ) );
                            short color = catacurses::dark_gray;
                            const short bold = 8;
                            switch( classify_snow( snow_mm ) ) {
                                case snow_cover::deep:
                                    color = catacurses::white + bold;
                                    break;
                                case snow_cover::medium:
                                    color = catacurses::cyan + bold;
                                    break;
                                case snow_cover::light:
                                    color = catacurses::green + bold;
                                    break;
                                case snow_cover::none:
                                    break;
                            }

                            std::string snow_str = string_format( "%.0f", snow_mm );
                            overlay_strings_cache_.emplace( player_to_screen( point_bub_ms( map_pos ) ),
                                                            formatted_text( snow_str, color,
                                                                    text_alignment::left ) );
                        }

                        if( g->display_overlay_state( ACTION_DISPLAY_VISIBILITY ) &&
                            g->displaying_visibility_creature && !invisible[0] ) {
                            const bool visibility = g->displaying_visibility_creature->sees( here, pos );

                            // color overlay.
                            SDL_Color block_color = visibility ? windowsPalette[catacurses::green] :
                                                    SDL_Color{ 192, 192, 192, 255 };
                            block_color.a = 100;
                            color_blocks_cache_.first = SDL_BLENDMODE_BLEND;
                            color_blocks_cache_.second.emplace( player_to_screen( point_bub_ms( map_pos ) ), block_color );

                            // overlay string
                            std::string visibility_str = visibility ? "+" : "-";
                            overlay_strings_cache_.emplace( player_to_screen( point_bub_ms( map_pos ) ) + quarter_tile,
                                                            formatted_text( visibility_str, catacurses::black,
                                                                    direction::NORTH ) );
                        }

                        static std::vector<SDL_Color> lighting_colors;
                        // color hue in the range of [0..10], 0 being white,  10 being blue
                        auto draw_debug_tile = [&]( const int color_hue, const std::string & text ) {
                            if( lighting_colors.empty() ) {
                                SDL_Color white = { 255, 255, 255, 255 };
                                SDL_Color blue = { 0, 0, 255, 255 };
                                lighting_colors = color_linear_interpolate( white, blue, 9 );
                            }
                            point tile_pos = player_to_screen( point_bub_ms( map_pos ) );

                            // color overlay
                            SDL_Color color = lighting_colors[std::min( std::max( 0, color_hue ), 10 )];
                            color.a = 100;
                            color_blocks_cache_.first = SDL_BLENDMODE_BLEND;
                            color_blocks_cache_.second.emplace( tile_pos, color );

                            // string overlay
                            overlay_strings_cache_.emplace(
                                tile_pos + quarter_tile,
                                formatted_text( text, catacurses::black, direction::NORTH ) );
                        };

                        if( g->display_overlay_state( ACTION_DISPLAY_LIGHTING ) ) {
                            if( g->displaying_lighting_condition == 0 ) {
                                const float light = here.ambient_light_at( tripoint_bub_ms( point_bub_ms( map_pos ), center.z() ) );
                                // note: lighting will be constrained in the [1.0, 11.0] range.
                                int intensity =
                                    static_cast<int>( std::max( 1.0, LIGHT_AMBIENT_LIT - light + 1.0 ) ) - 1;
                                draw_debug_tile( intensity, string_format( "%.1f", light ) );
                            }
                        }

                        if( g->display_overlay_state( ACTION_DISPLAY_TRANSPARENCY ) ) {
                            const float tr = here.light_transparency( tripoint_bub_ms( point_bub_ms( map_pos ), center.z() ) );
                            int intensity =  tr <= LIGHT_TRANSPARENCY_SOLID ? 10 :  static_cast<int>
                                             ( ( tr - LIGHT_TRANSPARENCY_OPEN_AIR ) * 8 );
                            draw_debug_tile( intensity, string_format( "%.2f", tr ) );
                        }
                    }

                    if( !invisible[0] ) {
                        const visibility_type vis_type = here.get_visibility( ll, cache );
                        if( would_apply_vision_effects( vis_type ) ) {
                            const Creature *critter = creatures.creature_at( pos, true );
                            if( has_draw_override( pos ) || you.has_memory_at( here.get_abs( pos ) ) ||
                                ( critter &&
                                  ( critter->has_flag( mon_flag_ALWAYS_VISIBLE )
                                    || you.sees_with_specials( *critter ) ) ) ) {
                                invisible[0] = true;
                            } else {
                                draw_points_cache_.tiles[zlevel][row].emplace_back( tile_render_info::tile_view_data{ pos },
                                        tile_render_info::tile_render_scratch{},
                                        tile_render_info::vision_effect{ vis_type } );
                                break;
                            }
                        }
                    }
                    for( int i = 0; i < 4; i++ ) {
                        const tripoint_bub_ms np = pos + neighborhood[i];
                        invisible[1 + i] = apply_visible( np, ch2, here );
                    }

                    tile_render_info::sprite sprite_var{ ll, invisible };
                    // Capture static-layer semantic content here, in the
                    // dirty-gated draw-cache rebuild, mirroring each draw_*
                    // layer function's normal (visible, non-override) branch.
                    // The static-layer draw functions read these captured copies
                    // in their normal visible branch instead of reading the map
                    // live every frame. Override/memory branches are not
                    // captured and stay on the live path: overrides are only
                    // populated transiently by explosion/construction/editmap
                    // previews, and the memory branch is the invisible path,
                    // both left for later work.
                    if( !invisible[0] ) {
                        // Terrain
                        const ter_id &cap_t = here.ter( pos );
                        if( cap_t ) {
                            int cap_subtile = 0;
                            int cap_rotation = 0;
                            const std::bitset<NUM_TERCONN> &connect_group = cap_t.obj().connect_to_groups;
                            const std::bitset<NUM_TERCONN> &rotate_group = cap_t.obj().rotate_to_groups;
                            if( connect_group.any() ) {
                                map::get_connect_values( pos, cap_subtile, cap_rotation, connect_group,
                                                         rotate_group, {} );
                            } else {
                                map::get_terrain_orientation( pos, cap_rotation, cap_subtile, {}, invisible,
                                                              rotate_group );
                            }
                            sprite_var.set_ter_content( cap_t, cap_subtile, cap_rotation );
                        }
                        // Furniture
                        const furn_id &cap_f = here.furn( pos );
                        if( cap_f ) {
                            const std::array<int, 4> fn = {
                                static_cast<int>( here.furn( pos + point::south ) ),
                                static_cast<int>( here.furn( pos + point::east ) ),
                                static_cast<int>( here.furn( pos + point::west ) ),
                                static_cast<int>( here.furn( pos + point::north ) )
                            };
                            int cap_subtile = 0;
                            int cap_rotation = 0;
                            const std::bitset<NUM_TERCONN> &connect_group = cap_f.obj().connect_to_groups;
                            const std::bitset<NUM_TERCONN> &rotate_group = cap_f.obj().rotate_to_groups;
                            if( connect_group.any() ) {
                                map::get_furn_connect_values( pos, cap_subtile, cap_rotation, connect_group,
                                                              rotate_group, {} );
                            } else {
                                map::get_tile_values_with_ter( pos, cap_f.to_i(), fn, cap_subtile, cap_rotation,
                                                               rotate_group );
                            }
                            sprite_var.set_furn_content( cap_f, cap_subtile, cap_rotation );
                        }
                        // Trap (only when the avatar can actually see it, matching draw_trap)
                        const trap &cap_tr = here.tr_at( pos );
                        if( !cap_tr.is_null() && cap_tr.can_see( pos, you ) ) {
                            const std::array<int, 4> tn = {
                                static_cast<int>( here.tr_at( pos + point::south ).loadid ),
                                static_cast<int>( here.tr_at( pos + point::east ).loadid ),
                                static_cast<int>( here.tr_at( pos + point::west ).loadid ),
                                static_cast<int>( here.tr_at( pos + point::north ).loadid )
                            };
                            int cap_subtile = 0;
                            int cap_rotation = 0;
                            map::get_tile_values( cap_tr.loadid.to_i(), tn, cap_subtile, cap_rotation, 0 );
                            sprite_var.set_trap_content( cap_tr.loadid, cap_subtile, cap_rotation );
                        }
                        // Partial construction (no orientation; presence only)
                        sprite_var.part_con_content = here.partial_con_at( pos ) != nullptr;
                        // Graffiti (rotation depends only on passability; text is
                        // the semantic content). Always recorded for visible tiles
                        // so the check can also catch a stale "appeared" graffiti.
                        if( here.has_graffiti_at( pos ) ) {
                            sprite_var.set_graffiti_content( here.graffiti_at( pos ),
                                                             here.passable( pos ) ? 1 : 0 );
                        } else {
                            sprite_var.set_graffiti_content( std::string{}, 0 );
                        }
                    }

                    draw_points_cache_.tiles[zlevel][row].emplace_back( tile_render_info::tile_view_data{ pos },
                            tile_render_info::tile_render_scratch{},
                            sprite_var );
                    const ter_t &surface = here.ter( pos ).obj();
                    const bool opaque_water = !underwater_view &&
                                              surface.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) &&
                                              surface.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
                                              !surface.has_flag( ter_furn_flag::TFLAG_WATER_CUBE );
                    // Deep water hides its submerged column from an above-water observer.
                    if( opaque_water || here.dont_draw_lower_floor( pos ) ) {
                        break;
                    }
                }
            }
        }

        // Upper floors need a terrain-only snapshot. Their whole cells remain
        // invisible: only wall faces reached by the floor-blocked sight pass
        // are captured, and no dynamic object layers consume these entries.
        upper_wall_points_.set_first_z( here.min_z() );
        upper_wall_points_.soft_clear();
        // Upper wall faces are an isometric-only effect. Orthographic tilesets
        // have zlevel_height == 0, so these sprites would be drawn on top of the
        // current level instead of above it; skip collecting them there.
        for( int zlevel = center.z() + 1; is_isometric() && zlevel <= here.max_z(); ++zlevel ) {
            const int dz = zlevel - center.z();
            const half_open_rectangle<point> range = is_isometric()
                    ? get_window_any_tile_range( { width, height }, dz )
                    : top_any_tile_range;
            const level_cache &wall_cache = here.access_cache( zlevel );
            for( int row = range.p_min.y; row < range.p_max.y; ++row ) {
                for( int col = range.p_min.x; col < range.p_max.x; ++col ) {
                    const std::optional<point> temp = tile_to_player( { col, row } );
                    if( !temp.has_value() ) {
                        continue;
                    }
                    const tripoint_bub_ms pos( point_bub_ms( temp.value() ), zlevel );
                    if( !here.inbounds( pos ) || pos.y() < min_visible.y || pos.y() > max_visible.y ||
                        pos.x() < min_visible.x || pos.x() > max_visible.x ) {
                        continue;
                    }
                    const point delta = pos.xy().raw() - you_pos.xy().raw();
                    if( delta.x * delta.x + delta.y * delta.y > MAX_VIEW_DISTANCE * MAX_VIEW_DISTANCE ||
                        wall_cache.floor_blocked_seen_cache[pos.x()][pos.y()] <= 0.0f ||
                        !here.has_wall_surface( pos ) ) {
                        continue;
                    }
                    const lit_level ll = here.apparent_light_on_wall_at( pos, cache );
                    if( here.get_visibility( ll, cache ) != visibility_type::CLEAR ) {
                        continue;
                    }

                    std::array<bool, 5> invisible{};
                    for( int i = 0; i < 4; ++i ) {
                        const tripoint_bub_ms np = pos + neighborhood[i];
                        invisible[i + 1] = np.y() < min_visible.y || np.y() > max_visible.y ||
                                           np.x() < min_visible.x || np.x() > max_visible.x ||
                                           here.get_visibility( here.apparent_light_on_wall_at( np, cache ),
                                                                cache ) != visibility_type::CLEAR;
                    }
                    const ter_id &cap_t = here.ter( pos );
                    int cap_subtile = 0;
                    int cap_rotation = 0;
                    const std::bitset<NUM_TERCONN> &connect_group = cap_t.obj().connect_to_groups;
                    const std::bitset<NUM_TERCONN> &rotate_group = cap_t.obj().rotate_to_groups;
                    if( connect_group.any() ) {
                        map::get_connect_values( pos, cap_subtile, cap_rotation, connect_group,
                                                 rotate_group, {}, true );
                    } else {
                        map::get_terrain_orientation( pos, cap_rotation, cap_subtile, {}, invisible,
                                                      rotate_group );
                    }
                    tile_render_info::sprite sprite_var{ ll, invisible };
                    sprite_var.set_ter_content( cap_t, cap_subtile, cap_rotation );
                    upper_wall_points_[zlevel][row].emplace_back( tile_render_info::tile_view_data{ pos },
                            tile_render_info::tile_render_scratch{}, sprite_var );
                }
            }
        }
        cache_rebuild.complete();
    }
    overlay_strings = overlay_strings_cache_;
    color_blocks = color_blocks_cache_;

    // Precompute creature positions once per draw so the critter layers can skip
    // the per-tile creature_at hash lookup (there are usually a handful of creatures
    // versus thousands of visible tiles). Consumed by draw_critter_at (early-out on
    // empty tiles) and draw_critter_above (skip the upward flying-shadow scan when
    // nothing is above). Matches creature_at's sources: monsters (incl.
    // hallucinations), npcs, and the avatar.
    m_creature_positions.clear();
    m_creature_columns.clear();
    for( Creature &cr : g->all_creatures() ) {
        const tripoint_bub_ms cpos = cr.pos_bub();
        m_creature_positions.insert( cpos );
        m_creature_columns.insert( cpos.xy() );
    }

    const half_open_rectangle<point> light_fill_area = smooth_lighting::lightmap_fill_area(
                min_visible, max_visible, screen_min, screen_max );
    const bool lit_this_frame = begin_smooth_lighting( cache, light_fill_area, draw_min_z,
                                center.z() );
    // lit states must not reach the overmap or UI sprites drawn after the map
    on_out_of_scope end_smooth_lighting( [this, lit_this_frame]() {
        smooth_lighting_active = false;
        lit_ground_dy = 0;
        lit_level_height_3d = 0;
        if( lit_this_frame ) {
            if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
                vp->end_lit();
            }
        }
    } );

    // Refresh dynamic field, item, and vehicle-part content every frame.
    // These values can change after the dirty-gated static snapshot was built,
    // so they still need live queries.  Keep them in one traversal of the draw
    // point cache: animation frames previously walked the same z/row/tile
    // structure three times before starting the layer loop.
    {
        CATA_PROFILE_SCOPE_NAMED( "tiles.dynamic_cache_refresh" );
        map &here = get_map();
        auto &vp_ov = vpart_override;
        for( int zlevel = center.z(); zlevel >= draw_min_z; zlevel-- ) {
            for( int row = min_row; row < max_row; row++ ) {
                auto *points = draw_points_cache_.tiles[zlevel].find( row );
                if( !points ) {
                    continue;
                }
                for( const std::size_t index : points->sprite_indices() ) {
                    tile_render_info &tri = ( *points )[index];
                    tile_render_info::sprite *const var =
                        &std::get<tile_render_info::sprite>( tri.var );

                    if( !var->invisible[0] ) {
                        const field &f = here.field_at( tri.view.pos );
                        const field_type_id disp_fld = f.displayed_field_type();
                        if( disp_fld ) {
                            var->set_field_content( disp_fld,
                                                    f.displayed_intensity() );
                        } else {
                            var->set_field_content( fd_null, 0 );
                        }

                        if( here.sees_some_items( tri.view.pos,
                                                  get_player_character() ) ) {
                            const maptile &tile = here.maptile_at( tri.view.pos );
                            const int count = static_cast<int>( tile.get_item_count() );
                            if( count > 0 ) {
                                const item &itm = tile.get_uppermost_item();
                                const mtype *const mon = itm.get_mtype();
                                var->set_item_content(
                                    itm.typeId(),
                                    mon ? mon->id : mtype_id::NULL_ID(),
                                    itm.has_itype_variant()
                                    ? itm.itype_variant().id : std::string{},
                                    count, true, itm.get_color_grading_mask() );
                            } else {
                                var->set_item_content( itype_id::NULL_ID(),
                                                       mtype_id::NULL_ID(), std::string{},
                                                       count, true );
                            }
                        } else {
                            var->set_item_content( itype_id::NULL_ID(),
                                                   mtype_id::NULL_ID(), std::string{},
                                                   0, false );
                        }
                    }

                    // Vehicle content has three cases in priority order:
                    // override, a visible live part, or an invisible memorized part.
                    const auto ov = vp_ov.find( tri.view.pos );
                    if( ov != vp_ov.end() && std::get<0>( ov->second ) ) {
                        const char part_mod = std::get<1>( ov->second );
                        var->set_vpart_content(
                            std::get<0>( ov->second ),
                            part_mod == 1 ? open_ :
                            part_mod == 2 ? broken : 0,
                            angle_to_dir4( std::get<2>( ov->second )
                                           - 270_degrees ),
                            std::string{},
                            std::string{},
                            std::get<3>( ov->second ) != 0,
                            std::nullopt );
                        continue;
                    }
                    if( !var->invisible[0] ) {
                        // Normal: read live vehicle data.
                        const optional_vpart_position ovp =
                            here.veh_at( tri.view.pos );
                        if( ovp ) {
                            const vehicle &veh = ovp->vehicle();
                            if( veh.is_subtile() ) {
                                const tripoint_rel_ms &world_rel = veh.part( ovp->part_index() ).precalc[0];
                                const vpart_display vd = veh.get_display_of_world_tile( world_rel );
                                if( !vd.id.is_null() ) {
                                    const int subtile =
                                        vd.is_open ? open_ :
                                        vd.is_broken ? broken : 0;
                                    const int rot4 = angle_to_dir4( veh.face.dir() - 270_degrees );
                                    var->set_vpart_content(
                                        vd.id, subtile, rot4,
                                        vd.variant.id, vd.carried_furn, vd.has_cargo,
                                        get_vpart_tint( veh, ovp->mount_pos3() ) );
                                    var->subtile_vparts = veh.get_subtile_sprites(
                                                              world_rel, !veh.is_passenger( get_player_character() ) );
                                    for( vehicle_part_sprite &entry : var->subtile_vparts ) {
                                        entry.sort_y = static_cast<float>( tri.view.pos.y() ) + entry.offset_y;
                                    }
                                    continue;
                                }
                            } else {
                                const vpart_display vd =
                                    veh.get_display_of_tile(
                                        ovp->mount_pos3() );
                                if( !vd.id.is_null() ) {
                                    const int subtile =
                                        vd.is_open ? open_ :
                                        vd.is_broken ? broken : 0;
                                    var->set_vpart_content(
                                        vd.id, subtile,
                                        angle_to_dir4( veh.face.dir()
                                                       - 270_degrees ),
                                        vd.variant.id,
                                        vd.carried_furn,
                                        vd.has_cargo,
                                        get_vpart_tint( veh,
                                                        ovp->mount_pos3() ) );
                                    continue;
                                }
                            }
                        }
                    } else {
                        // Memory: invisible tile.
                        const memorized_tile &t =
                            get_vpart_memory_at(
                                here.get_abs( tri.view.pos ) );
                        std::string_view tid = t.get_dec_id();
                        if( !tid.empty() ) {
                            std::string_view tvar;
                            const size_t sep = tid.find(
                                                   vehicles::variant_separator );
                            if( sep != std::string::npos ) {
                                tvar = tid.substr( sep + 1 );
                                tid = tid.substr( 0, sep );
                            }
                            var->set_vpart_content(
                                vpart_id( std::string( tid ) ),
                                t.get_dec_subtile(),
                                t.get_dec_rotation(),
                                std::string( tvar ),
                                std::string{},
                                false,
                                std::nullopt );
                            var->subtile_vparts = t.get_vehicle_parts();
                            for( vehicle_part_sprite &entry : var->subtile_vparts ) {
                                entry.sort_y = static_cast<float>( tri.view.pos.y() ) + entry.offset_y;
                            }
                            continue;
                        }
                    }
                    // No vehicle part on this tile
                    var->set_vpart_content(
                        vpart_id::NULL_ID(), 0, 0,
                        std::string{}, std::string{},
                        false, std::nullopt );
                }
            }
        }
    }

    {
        CATA_PROFILE_SCOPE_NAMED( "tiles.layer_loop" );

        // Build only the layers that can produce output this frame.  Zone marks
        // and revival indicators are normally inactive; keeping them out of the
        // hot loop avoids a function call and lookup for every visible tile.
        using draw_layer = decltype( &cata_tiles::draw_furniture );
        std::array<draw_layer, 11> drawing_layers;
        std::size_t drawing_layer_count = 0;
        const auto add_layer = [&]( const draw_layer layer ) {
            drawing_layers[drawing_layer_count++] = layer;
        };
        add_layer( &cata_tiles::draw_terrain );
        add_layer( &cata_tiles::draw_furniture );
        add_layer( &cata_tiles::draw_graffiti );
        add_layer( &cata_tiles::draw_trap );
        add_layer( &cata_tiles::draw_part_con );
        add_layer( &cata_tiles::draw_field_or_item );
        add_layer( &cata_tiles::draw_vpart_no_roof );
        add_layer( &cata_tiles::draw_vpart_roof );
        add_layer( &cata_tiles::draw_critter_at );
        if( g->is_zones_manager_open() ) {
            add_layer( &cata_tiles::draw_zone_mark );
        }
        if( tileset_ptr->find_tile_type( ZOMBIE_REVIVAL_INDICATOR ) ) {
            add_layer( &cata_tiles::draw_zombie_revival_indicators );
        }

        // Skip drawing shadow of critters above if there is no shadow sprite
        bool do_draw_shadow = false;
        if( find_tile_looks_like( "shadow", TILE_CATEGORY::NONE, "" ) ) {
            do_draw_shadow = true;
        }

        // Multi z-level draw mode
        // Start drawing from the lowest visible z-level (some off-screen tiles
        // are considered visible here to simplify the logic.)
        // Collect gliding critters during the row loop; they are redrawn on top in a
        // deferred overlay pass below so terrain painted in later rows can't cover them.
        m_deferred_glide_critters.clear();
        m_collecting_glide_critters = !m_creature_anims.empty() || !m_creature_hit_anims.empty() ||
                                      !m_creature_attack_anims.empty();
        m_deferred_subtile_tiles.clear();
        m_deferred_subtile_critters.clear();
        m_deferring_subtile_pass = true;
        int cur_zlevel = std::max( center.z() - here.observer_z_range( get_avatar() ), here.min_z() );
        bool draw_aborted = false;
        const cata_shader::variant_pass *const tint_vp = get_shared_variant_pass();
        const bool shader_tint = tint_vp && tint_vp->tint_available();
        const bool tint_overlay = !tint_overlay_disabled() && !smooth_lighting_active &&
                                  ( shader_tint || !is_isometric() );
        on_out_of_scope clear_tint_state( [this]() {
            m_cur_tint = nullptr;
            m_zlev_tint_bound = false;
        } );
        struct tinted_tile_scratch {
            tripoint_bub_ms position;
            sprite_screen_bounds bounds;
            small_literal_vector<tint_sprite_record, 4> sprites;
            tile_tint color;
        };
        struct row_sprite_entry {
            tile_render_info *tile = nullptr;
            tinted_tile_scratch *tint = nullptr;
            unsigned sparse_layers = 0;
        };
        using tile_preparation::layer_none;
        using tile_preparation::layer_graffiti;
        using tile_preparation::layer_trap;
        using tile_preparation::layer_part_con;
        using tile_preparation::layer_field_item;
        using tile_preparation::layer_vpart;
        using tile_preparation::layer_critter;
        using tile_preparation::layer_revival;
        // Capture live queries only on the renderer owner. Pure preparation may
        // run on workers; neither tile pointers nor cache references escape.
        const auto capture_preparation = [&]( const tile_render_info & p,
        const level_cache & level, bool colored ) {
            tile_preparation::input values;
            const auto *var = std::get_if<tile_render_info::sprite>( &p.var );
            if( !var ) {
                return values;
            }
            values.sprite = true;
            values.invisible = var->invisible[0];
            values.graffiti = !var->graffiti_content.empty();
            values.graffiti_override = !graffiti_override.empty() &&
                                       graffiti_override.find( p.view.pos ) != graffiti_override.end();
            values.trap = static_cast<bool>( var->trap_content );
            values.trap_override_active = !trap_override.empty();
            values.construction = var->part_con_content;
            values.field = static_cast<bool>( var->field_content );
            values.visible_items = var->sees_items && var->item_count > 0;
            values.field_override = !field_override.empty() &&
                                    field_override.find( p.view.pos ) != field_override.end();
            values.item_override = !item_override.empty() &&
                                   item_override.find( p.view.pos ) != item_override.end();
            values.vehicle = !var->vpart_content.is_null();
            values.vehicle_override = !vpart_override.empty() &&
                                      vpart_override.find( p.view.pos ) != vpart_override.end();
            values.creature = m_creature_positions.find( p.view.pos ) != m_creature_positions.end();
            values.shadow = do_draw_shadow &&
                            m_creature_columns.find( p.view.pos.xy() ) != m_creature_columns.end();
            values.creature_override = !monster_override.empty() &&
                                       monster_override.find( p.view.pos ) != monster_override.end();
            if( colored && var->ll != lit_level::DARK && var->ll != lit_level::BLANK &&
                var->ll != lit_level::MEMORIZED ) {
                const auto &light = level.light_color_cache[p.view.pos.x()][p.view.pos.y()];
                values.tint_eligible = light.is_colored();
                if( values.tint_eligible ) {
                    values.light = {{ light.r, light.g, light.b }};
                    values.scalar_light = level.lm[p.view.pos.x()][p.view.pos.y()].max();
                }
            }
            return values;
        };
        if( !preparation_ ) {
            preparation_ = std::make_unique<tile_preparation::frame>(
                               static_cast<unsigned>( get_option<int>( "RENDER_PREPARATION_WORKERS" ) ) );
        }
        std::size_t preparation_tiles = 0;
        if( preparation_->worker_count() != 0 ) {
            CATA_PROFILE_SCOPE_NAMED( "tiles.preparation_preflight" );
            for( int z = cur_zlevel; z <= center.z(); ++z ) {
                const auto &range = is_isometric() ? z_any_tile_range[center.z() - z] : top_any_tile_range;
                for( int row = range.p_min.y; row < range.p_max.y; ++row ) {
                    if( const auto *points = draw_points_cache_.tiles[z].find( row ) ) {
                        preparation_tiles += points->size();
                    }
                }
            }
        }
        // Small views keep direct serial preparation, including when workers
        // were requested: avoid capturing/copying a frame that will not queue.
        tile_preparation::frame::lease preparation_lease = preparation_->try_acquire( preparation_tiles );
        const bool captured_frame = static_cast<bool>( preparation_lease );
        if( captured_frame ) {
            auto &inputs = preparation_->capture();
            {
                CATA_PROFILE_SCOPE_NAMED( "tiles.capture_preparation" );
                for( int z = cur_zlevel; z <= center.z(); ++z ) {
                    const auto &range = is_isometric() ? z_any_tile_range[center.z() - z] : top_any_tile_range;
                    const level_cache &level = here.access_cache( z );
                    const bool colored = level.has_colored_lights && tint_overlay;
                    for( int row = range.p_min.y; row < range.p_max.y; ++row ) {
                        if( const auto *points = draw_points_cache_.tiles[z].find( row ) ) {
                            for( const tile_render_info &tile : *points ) {
                                inputs.push_back( capture_preparation( tile, level, colored ) );
                            }
                        }
                    }
                }
            }
            preparation_->prepare();
            CATA_PROFILE_PLOT( "tiles.preparation_inputs", static_cast<int64_t>( inputs.size() ) );
            CATA_PROFILE_PLOT( "tiles.preparation_workers_used",
                               static_cast<int64_t>( preparation_->used_workers() ) );
        }
        std::size_t preparation_index = 0;
        std::vector<row_sprite_entry> row_sprites;
        std::unordered_map<tripoint_abs_omt, snow_cover> snow_cover_for_cell;
        const weather_manager &weather = get_weather_const();
        const auto ground_snow = [&]( const tripoint_bub_ms & pos ) {
            if( !here.inbounds( pos ) || here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos ) ||
                here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, pos ) ) {
                return snow_cover::none;
            }
            const tripoint_abs_omt cell = snow_climate_cell( project_to<coords::omt>( here.get_abs( pos ) ) );
            auto [entry, inserted] = snow_cover_for_cell.try_emplace( cell, snow_cover::none );
            if( inserted ) {
                entry->second = classify_snow( weather.get_snow_depth_mm( cell ) );
            }
            if( entry->second == snow_cover::none || here.is_open_air( pos ) || here.is_roofed( pos ) ) {
                return snow_cover::none;
            }
            return entry->second;
        };
        std::vector<tinted_tile_scratch> row_tinted;
        while( cur_zlevel <= center.z() && !draw_aborted ) {
            const half_open_rectangle<point> &cur_any_tile_range = is_isometric()
                    ? z_any_tile_range[center.z() - cur_zlevel] : top_any_tile_range;
            // For each row
            const bool iso = is_isometric();
            const level_cache &zlev_cache = here.access_cache( cur_zlevel );
            // Shader tint also supports iso views; software retains the bounded
            // ortho silhouette path.
            const bool zlev_has_color = zlev_cache.has_colored_lights && tint_overlay;
            m_zlev_tint_bound = shader_tint && zlev_has_color;
            lit_ground_dy = divide_round_down( -( cur_zlevel - center.z() ) * zlevel_height * tile_width,
                                               tileset_ptr->get_tile_width() );
            lit_level_height_3d = ( cur_zlevel - center.z() ) * zlevel_height;
            for( int row = cur_any_tile_range.p_min.y; row < cur_any_tile_range.p_max.y; row ++ ) {
                if( renderer_should_abort_frame() || command_frame.order().cancelled() ) {
                    // Abort emitting tiles mid-draw. Post-loop bookkeeping still runs
                    // so map memory and overrides stay consistent; invalidation kept
                    // for the next frame.
                    draw_aborted = true;
                    break;
                }
                // --- Per-tile prepass ---
                // Initialize base height and decide which tiles need a colored light
                // tint overlay. We do this before the layer loop so that:
                //   (a) we can skip bounds/sprite tracking for tiles that won't be tinted,
                //   (b) the overlay pass later can iterate only tinted tiles.
                auto *points = draw_points_cache_.tiles[cur_zlevel].find( row );
                if( !points ) {
                    continue;
                }
                draw_points_cache_t::row_vec &row_points = *points;
                row_sprites.clear();
                row_tinted.clear();
                if( row_sprites.capacity() < row_points.size() ) {
                    row_sprites.reserve( row_points.size() );
                }
                if( row_tinted.capacity() < row_points.size() ) {
                    // Keeps pointers stored in row_sprites stable while tinted
                    // sidecars are appended during this row's prepass.
                    row_tinted.reserve( row_points.size() );
                }
                for( const std::size_t index : row_points.sprite_indices() ) {
                    tile_render_info &p = row_points[index];
                    p.scratch.height_3d = ( cur_zlevel - center.z() ) * zlevel_height;
                    const tile_preparation::result prepared = captured_frame ?
                            preparation_->results()[preparation_index + index] :
                            tile_preparation::prepare( capture_preparation( p, zlev_cache, zlev_has_color ) );
                    row_sprites.push_back( { &p, nullptr, prepared.layers } );
                    if( prepared.tint[3] == 0 ) {
                        continue;
                    }
                    row_tinted.emplace_back();
                    tinted_tile_scratch &tint = row_tinted.back();
                    tint.position = p.view.pos;
                    tint.color = { prepared.tint[0], prepared.tint[1], prepared.tint[2], prepared.tint[3] };
                    row_sprites.back().tint = &tint;
                }
                // Worker capture still contains every entry. The row's owned
                // indices select results without changing that original order.
                preparation_index += row_points.size();
                // --- Layer loop ---
                // Draw all layers (terrain, furniture, items, creatures, etc.).
                // For ortho tinted tiles, we wire up m_cur_bounds and m_cur_tint_sprites
                // so that draw_sprite_at accumulates the screen extent and records
                // each sprite for later silhouette replay. Zone marks and revival
                // indicators are UI overlays that shouldn't affect tint bounds.
                for( std::size_t layer_index = 0; layer_index < drawing_layer_count; ++layer_index ) {
                    const draw_layer f = drawing_layers[layer_index];
                    const unsigned required_layer =
                        f == &cata_tiles::draw_graffiti ? layer_graffiti :
                        f == &cata_tiles::draw_trap ? layer_trap :
                        f == &cata_tiles::draw_part_con ? layer_part_con :
                        f == &cata_tiles::draw_field_or_item ? layer_field_item :
                        ( f == &cata_tiles::draw_vpart_no_roof || f == &cata_tiles::draw_vpart_roof ) ?
                        layer_vpart :
                        f == &cata_tiles::draw_critter_at ? layer_critter :
                        f == &cata_tiles::draw_zombie_revival_indicators ? layer_revival : layer_none;
                    if( f == &cata_tiles::draw_furniture && cur_zlevel >= 0 ) {
                        bool drew_snow = false;
                        bool overlay_ready = false;
                        const bool draw_relief = cur_zlevel == 0 && north_america::elevation_active();
                        const int base = ( cur_zlevel - center.z() ) * zlevel_height;
                        for( const row_sprite_entry &entry : row_sprites ) {
                            const tile_render_info::sprite &var = std::get<tile_render_info::sprite>( entry.tile->var );
                            if( var.invisible[0] ) {
                                continue;
                            }
                            const tripoint_bub_ms &position = entry.tile->view.pos;
                            const point slope = draw_relief ?
                                                north_america::surface_slope( here, position ) : point::zero;
                            const int shade = north_america::surface_relief_shade( slope );
                            const snow_cover cover = ground_snow( position );
                            if( cover == snow_cover::none && std::abs( shade ) < 7 ) {
                                continue;
                            }
                            if( !overlay_ready ) {
                                if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
                                    if( !vp->flush() ) {
                                        display_buffer_scope_signal_recovery_required();
                                        throw std::runtime_error( "Ground overlay failed to restore renderer state" );
                                    }
                                }
                                overlay_ready = true;
                            }
                            const point screen = player_to_screen( position.xy() );
                            if( std::abs( shade ) >= 7 ) {
                                const uint8_t gray = shade > 0 ? 255 : 0;
                                const uint8_t alpha = std::abs( shade ) * ( var.ll == lit_level::LOW ? 1 : 2 );
                                SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
                                if( !iso ) {
                                    SetRenderDrawColor( renderer, gray, gray, gray, alpha );
                                    const SDL_Rect area{ screen.x, screen.y - base, tile_width, tile_height };
                                    RenderFillRect( renderer, &area );
                                } else {
                                    const float x = screen.x;
                                    const float width = tile_width;
                                    const float height = width / 2.0f;
                                    const float y = screen.y - base + tile_height - height;
                                    const float tone = gray / 255.0f;
                                    const SDL_FColor color{ tone, tone, tone, alpha / 255.0f };
                                    const SDL_Vertex vertices[] = {
                                        { { x + width / 2, y }, color, { 0, 0 } },
                                        { { x + width, y + height / 2 }, color, { 0, 0 } },
                                        { { x + width / 2, y + height }, color, { 0, 0 } },
                                        { { x, y + height / 2 }, color, { 0, 0 } }
                                    };
                                    static constexpr int indices[] = { 0, 1, 2, 0, 2, 3 };
                                    SDL_RenderGeometry( renderer.get(), nullptr, vertices, 4, indices, 6 );
                                }
                                SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
                            }
                            if( cover == snow_cover::none ) {
                                continue;
                            }
                            const SDL_Texture_Ptr &texture = get_snow_texture();
                            if( !texture ) {
                                continue;
                            }
                            drew_snow = true;
                            const SDL_Rect source = snow_sprite( cover, here.get_abs( position ).xy() );
                            const uint8_t light = var.ll == lit_level::LOW ? 145 : 255;
                            if( !iso ) {
                                const SDL_Rect area{ screen.x, screen.y - base, tile_width, tile_height };
                                SetTextureColorMod( texture, light, light, light );
                                RenderCopy( renderer, texture, &source, &area );
                            } else {
                                const float x = screen.x;
                                const float width = tile_width;
                                const float height = width / 2.0f;
                                const float y = screen.y - base + tile_height - height;
                                const float u0 = static_cast<float>( source.x ) / snow_sheet_width;
                                const float v0 = static_cast<float>( source.y ) / snow_sheet_height;
                                const float u1 = static_cast<float>( source.x + source.w ) / snow_sheet_width;
                                const float v1 = static_cast<float>( source.y + source.h ) / snow_sheet_height;
                                const float tone = light / 255.0f;
                                const SDL_FColor color{ tone, tone, tone, 1.0f };
                                const SDL_Vertex vertices[] = {
                                    { { x + width / 2, y }, color, { u0, v0 } },
                                    { { x + width, y + height / 2 }, color, { u1, v0 } },
                                    { { x + width / 2, y + height }, color, { u1, v1 } },
                                    { { x, y + height / 2 }, color, { u0, v1 } }
                                };
                                static constexpr int indices[] = { 0, 1, 2, 0, 2, 3 };
                                SDL_RenderGeometry( renderer.get(), texture.get(), vertices, 4, indices, 6 );
                            }
                        }
                        if( drew_snow && !iso ) {
                            SetTextureColorMod( get_snow_texture(), 255, 255, 255 );
                        }
                    }
                    const bool track_bounds = !iso &&
                                              f != &cata_tiles::draw_zone_mark &&
                                              f != &cata_tiles::draw_zombie_revival_indicators;
                    const auto draw_sprite = [&]( row_sprite_entry & entry,
                    const tile_render_info::sprite & var ) {
                        tile_render_info &p = *entry.tile;
                        const bool ortho_tint = track_bounds && entry.tint && !shader_tint && !iso;
                        m_cur_tint = track_bounds && entry.tint && shader_tint
                                     ? &entry.tint->color : nullptr;
                        m_cur_bounds = ortho_tint ? &entry.tint->bounds : nullptr;
                        m_cur_tint_sprites = ortho_tint ? &entry.tint->sprites : nullptr;

                        // Get visibility variables
                        lit_level ll = var.ll;
                        std::array<bool, 5> invisible = var.invisible;

                        // Point the static-layer draw functions at this tile's
                        // cached draw point so their normal visible branch draws
                        // the terrain/furniture/trap/partial-construction/graffiti
                        // from the captured content instead of reading the map
                        // live. Mirrors the m_cur_bounds pattern: per-tile state
                        // handed to the layer functions without changing their
                        // shared signature.
                        m_cur_tile = &p;

                        if( f == &cata_tiles::draw_vpart_no_roof || f == &cata_tiles::draw_vpart_roof ) {
                            int temp_height_3d = p.scratch.height_3d;
                            // Reset height_3d to base when drawing vehicles
                            p.scratch.height_3d = ( cur_zlevel - center.z() ) * zlevel_height;
                            // Draw
                            if( !( this->*f )( p.view.pos, ll, p.scratch.height_3d, invisible ) ) {
                                // If no vpart drawn, revert height_3d changes
                                p.scratch.height_3d = temp_height_3d;
                            }
                        } else if( f == &cata_tiles::draw_critter_at ) {
                            // Draw
                            if( !( this->*f )( p.view.pos, ll, p.scratch.height_3d, invisible ) && do_draw_shadow &&
                                here.dont_draw_lower_floor( p.view.pos ) ) {
                                // Draw shadow of flying critters on bottom-most tile if no other critter drawn
                                draw_critter_above( p.view.pos, ll, p.scratch.height_3d, invisible );
                            }
                        } else {
                            // Draw
                            ( this->*f )( p.view.pos, ll, p.scratch.height_3d, invisible );
                        }
                    };

                    if( f == &cata_tiles::draw_terrain ) {
                        // Vision-effect entries only produce output in the terrain
                        // pass.  Process them once here, then keep the remaining
                        // layers on the compact row_sprites pointer list.
                        std::size_t sprite_index = 0;
                        for( tile_render_info &p : row_points ) {
                            if( const tile_render_info::vision_effect *const var =
                                    std::get_if<tile_render_info::vision_effect>( &p.var ) ) {
                                m_cur_bounds = nullptr;
                                m_cur_tint_sprites = nullptr;
                                p.scratch.height_3d = ( cur_zlevel - center.z() ) * zlevel_height;
                                apply_vision_effects( p.view.pos, var->vis, p.scratch.height_3d );
                            } else {
                                row_sprite_entry &entry = row_sprites[sprite_index++];
                                draw_sprite( entry, std::get<tile_render_info::sprite>( p.var ) );
                            }
                        }
                    } else {
                        for( row_sprite_entry &entry : row_sprites ) {
                            if( required_layer && !( entry.sparse_layers & required_layer ) ) {
                                continue;
                            }
                            draw_sprite( entry,
                                         std::get<tile_render_info::sprite>( entry.tile->var ) );
                        }
                    }
                }
                m_cur_bounds = nullptr;
                m_cur_tint_sprites = nullptr;
                m_cur_tile = nullptr;
                m_cur_tint = nullptr;

                // --- Colored light tint overlay ---
                // After all content layers are drawn, overlay a color tint on tiles
                // that have colored light (emergency beacons, colored fields,
                // dawn/dusk light, etc). Tint eligibility and color were precomputed
                // in the per-tile prepass above; row_tinted holds only eligible tiles.
                if( !shader_tint && !row_tinted.empty() ) {
                    if( !command_frame.valid( tileset_ptr ) ) {
                        draw_aborted = true;
                        break;
                    }
                    // Sprite rendering can leave a variant shader bound across same-variant
                    // runs. The tint overlay is plain renderer geometry/copy work, so it must
                    // start from null GPU render state or SDL3 may apply the sprite shader to
                    // only part of a row depending on which sprite path was hit first.
                    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
                        if( !vp->flush() ) {
                            display_buffer_scope_signal_recovery_required();
                            throw std::runtime_error(
                                "cata_tiles::draw: variant_pass flush failed before tint overlay; renderer in undefined state" );
                        }
                    }
                    const int zlev_base = ( cur_zlevel - center.z() ) * zlevel_height;
                    if( iso ) {
                        // Iso: flat tint rect over the tile footprint (unchanged
                        // from the original tint overlay code).
                        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
                        for( const tinted_tile_scratch &tint : row_tinted ) {
                            if( !command_frame.valid( tileset_ptr ) ) {
                                draw_aborted = true;
                                break;
                            }
                            const point screen = player_to_screen( tint.position.xy() );
                            const SDL_Rect draw_rect = {
                                screen.x, screen.y - zlev_base, tile_width, tile_height
                            };
                            geometry->rect( renderer, draw_rect,
                                            SDL_Color{ tint.color.r, tint.color.g, tint.color.b, tint.color.a } );
                        }
                        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
                    } else {
                        // Ortho: hybrid tint overlay with two paths.
                        //
                        // "Simple" tiles whose sprites fit inside the tile footprint
                        // get a cheap colored rect (same as iso). "Complex" tiles
                        // with oversized sprites (tall 32x64 characters, multi-layer
                        // gear, etc) would show a color seam at the tile boundary or
                        // a rectangular halo around transparent padding. These use a
                        // per-pixel silhouette mask instead:
                        //
                        //   1. Switch render target to a scratch texture (tint_mask_tex).
                        //   2. Replay recorded sprites using their white silhouette
                        //      variants (RGB=255, original alpha). This builds a
                        //      combined alpha mask of the tile's visible pixels.
                        //   3. Switch back to the display buffer and composite the
                        //      mask with the tile's tint color/alpha.
                        //
                        // Complex tiles are batched: contiguous tiles with the same
                        // tint color share a single target switch + composite. A union
                        // area growth cap (2x sum of member areas) prevents degenerate
                        // batches when tiles are far apart in screen space.

                        std::vector<const tinted_tile_scratch *> batch_tiles;
                        SDL_Color batch_color = { 0, 0, 0, 0 };
                        SDL_Rect batch_union = { 0, 0, 0, 0 };
                        int64_t batch_sum_area = 0;
                        SDL_Rect saved_clip;
                        bool clip_saved = false;

                        // Flush the current complex-tile batch: render all accumulated
                        // silhouettes into the mask texture, then composite to screen.
                        auto flush_tint_batch = [&]() {
                            if( batch_tiles.empty() ) {
                                return;
                            }
                            ensure_tint_mask_texture( batch_union.w, batch_union.h );
                            if( !tint_mask_tex ) {
                                batch_tiles.clear();
                                batch_sum_area = 0;
                                return;
                            }

                            // Save display-buffer clip so Phase 2 can restore it.
                            if( !clip_saved ) {
                                RenderGetClipRect( renderer, &saved_clip );
                                clip_saved = true;
                            }

                            // Phase 1: build the silhouette mask.
                            {
                                scoped_render_target mask_scope( renderer, tint_mask_tex.get()
                                                                 , get_shared_variant_pass()
                                                               );
                                if( !mask_scope.is_valid() ) {
                                    // variant_pass may have failed to unbind; later
                                    // target switches would cross with shader bound.
                                    batch_tiles.clear();
                                    batch_sum_area = 0;
                                    if( !mask_scope.boundary_intact() ) {
                                        // Boundary lost: latch so the enclosing dtor skips detach.
                                        display_buffer_scope_signal_recovery_required();
                                    }
                                    throw std::runtime_error( mask_scope.boundary_intact()
                                                              ? "cata_tiles::flush_tint_batch: variant_pass refused boundary"
                                                              : "cata_tiles::flush_tint_batch: scoped_render_target boundary lost" );
                                }
                                // Clip is per-target; clear defensively for reused mask.
                                RenderSetClipRect( renderer, nullptr );
                                SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
                                SetRenderDrawColor( renderer, 255, 255, 255, 0 );
                                const SDL_Rect clear_rect = { 0, 0, batch_union.w, batch_union.h };
                                RenderFillRect( renderer, &clear_rect );

                                for( const tinted_tile_scratch *bp : batch_tiles ) {
                                    for( const tint_sprite_record &rec : bp->sprites ) {
                                        const texture *sil = tileset_ptr->get_silhouette_tile( rec.sprite_index );
                                        if( !sil ) {
                                            if( !invalid_silhouette_sprite && classify_silhouette_miss(
                                                    tileset_ptr->get_bake_plan_at_upload(),
                                                    tileset_ptr->get_default_item_highlight_index(),
                                                    rec.sprite_index ) == silhouette_miss::invalid ) {
                                                invalid_silhouette_sprite = rec.sprite_index;
                                            }
                                            continue;
                                        }
                                        // Translate to mask-local coordinates.
                                        SDL_Rect mask_dest = {
                                            rec.destination.x - batch_union.x,
                                            rec.destination.y - batch_union.y,
                                            rec.destination.w,
                                            rec.destination.h
                                        };
                                        const auto &atlas = sil->get_texture_ptr();
                                        Uint8 saved_alpha = 255;
                                        SDL_BlendMode saved_blend = SDL_BLENDMODE_BLEND;
                                        SDL_GetTextureAlphaMod( atlas.get(), &saved_alpha );
                                        SDL_GetTextureBlendMode( atlas.get(), &saved_blend );
                                        SetTextureBlendMode( atlas, SDL_BLENDMODE_BLEND );
                                        SetTextureAlphaMod( atlas, static_cast<Uint8>( std::lround(
                                                                saved_alpha * rec.opacity ) ) );
                                        sil->render_copy_ex( renderer, &mask_dest, rec.angle, nullptr,
                                                             static_cast<CataFlipMode>( rec.flip ) );
                                        SetTextureAlphaMod( atlas, saved_alpha );
                                        SetTextureBlendMode( atlas, saved_blend );
                                    }
                                }
                                // Explicit restore before phase 2 so a failure
                                // aborts compositing instead of leaving the draw
                                // landing in the mask.
                                if( !mask_scope.restore() ) {
                                    batch_tiles.clear();
                                    batch_sum_area = 0;
                                    if( !mask_scope.boundary_intact() ) {
                                        display_buffer_scope_signal_recovery_required();
                                    }
                                    throw std::runtime_error( mask_scope.boundary_intact()
                                                              ? "cata_tiles::flush_tint_batch: variant_pass refused boundary on restore"
                                                              : "cata_tiles::flush_tint_batch: failed to restore display_buffer render target" );
                                }
                            }

                            // Phase 2: composite the mask to the display buffer.
                            RenderSetClipRect( renderer, &saved_clip );

                            const SDL_Rect comp_src = { 0, 0, batch_union.w, batch_union.h };
                            SetTextureColorMod( tint_mask_tex, batch_color.r,
                                                batch_color.g, batch_color.b );
                            SetTextureAlphaMod( tint_mask_tex, batch_color.a );
                            RenderCopy( renderer, tint_mask_tex, &comp_src, &batch_union );
                            SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );

                            batch_tiles.clear();
                            batch_sum_area = 0;
                        };

                        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
                        for( const tinted_tile_scratch &tint : row_tinted ) {
                            if( !command_frame.valid( tileset_ptr ) ) {
                                draw_aborted = true;
                                break;
                            }
                            const point screen = player_to_screen( tint.position.xy() );
                            const SDL_Rect tile_rect = {
                                screen.x, screen.y - zlev_base, tile_width, tile_height
                            };

                            // Simple: all recorded sprites fit inside the tile rect,
                            // so a flat colored rect matches the sprite extent exactly.
                            const bool simple = !tint.bounds.valid ||
                                                tint.sprites.empty() ||
                                                ( tint.bounds.x >= tile_rect.x &&
                                                  tint.bounds.y >= tile_rect.y &&
                                                  tint.bounds.x + tint.bounds.w <= tile_rect.x + tile_rect.w &&
                                                  tint.bounds.y + tint.bounds.h <= tile_rect.y + tile_rect.h );
                            if( simple ) {
                                // Must flush any pending complex batch before drawing
                                // a simple tile to preserve correct draw order.
                                flush_tint_batch();
                                const SDL_Color tc = { tint.color.r, tint.color.g, tint.color.b, tint.color.a };
                                // SDL3's straight-alpha draw-color modulation renders the fill
                                // dimmer than the expected tint intensity. Composite as a
                                // premultiplied source: out = tint*a + dst*(1-a).
                                const Uint8 a = tc.a;
                                SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND_PREMULTIPLIED );
                                SetRenderDrawColor( renderer,
                                                    static_cast<Uint8>( tc.r * a / 255 ),
                                                    static_cast<Uint8>( tc.g * a / 255 ),
                                                    static_cast<Uint8>( tc.b * a / 255 ),
                                                    a );
                                RenderFillRect( renderer, &tile_rect );
                                continue;
                            }

                            // Complex: sprites extend beyond the tile footprint.
                            // Accumulate into the current batch or start a new one.

                            // Color change forces a new batch.
                            const SDL_Color tile_tc = { tint.color.r, tint.color.g, tint.color.b, tint.color.a };
                            if( batch_tiles.empty() ||
                                std::memcmp( &batch_color, &tile_tc, sizeof( SDL_Color ) ) != 0 ) {
                                flush_tint_batch();
                                batch_color = tile_tc;
                            }
                            // Area growth cap: if the union bounding box would exceed
                            // 2x the summed area of its members, the batch has too
                            // much empty space and the mask texture is wastefully large.
                            if( !batch_tiles.empty() ) {
                                // NOLINTNEXTLINE(cata-combine-locals-into-point)
                                const int new_x = std::min( batch_union.x,
                                                            tint.bounds.x );
                                const int new_y = std::min( batch_union.y, tint.bounds.y );
                                const int new_r = std::max( batch_union.x + batch_union.w,
                                                            tint.bounds.x + tint.bounds.w );
                                const int new_b = std::max( batch_union.y + batch_union.h,
                                                            tint.bounds.y + tint.bounds.h );
                                const int64_t union_area = static_cast<int64_t>( new_r - new_x ) *
                                                           ( new_b - new_y );
                                const int64_t sum_area = batch_sum_area +
                                                         static_cast<int64_t>( tint.bounds.w ) * tint.bounds.h;
                                if( union_area > sum_area * 2 ) {
                                    flush_tint_batch();
                                    batch_color = tile_tc;
                                }
                            }
                            // Grow the batch union rect to include this tile.
                            if( batch_tiles.empty() ) {
                                batch_union = {
                                    tint.bounds.x, tint.bounds.y,
                                    tint.bounds.w, tint.bounds.h
                                };
                                batch_sum_area = static_cast<int64_t>( tint.bounds.w ) * tint.bounds.h;
                            } else {
                                const int nx = std::min( batch_union.x, tint.bounds.x );
                                const int ny = std::min( batch_union.y, tint.bounds.y );
                                const int nr = std::max( batch_union.x + batch_union.w,
                                                         tint.bounds.x + tint.bounds.w );
                                const int nb = std::max( batch_union.y + batch_union.h,
                                                         tint.bounds.y + tint.bounds.h );
                                batch_union = { nx, ny, nr - nx, nb - ny };
                                batch_sum_area += static_cast<int64_t>( tint.bounds.w ) * tint.bounds.h;
                            }
                            batch_tiles.push_back( &tint );
                        }
                        flush_tint_batch();
                        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
                    }
                }
            }
            // --- Per-z-level deferred sub-tile vehicle + critter flush ---
            // Paint all sub-tile non-roof parts across this z-level after the ground
            // row loop (so southern terrain rows never slice north-edge shifted sprites),
            // followed by interior riders, roofs, and nearby exterior critters.
            m_deferring_subtile_pass = false;
            const bool prev_collecting_glide = m_collecting_glide_critters;
            m_collecting_glide_critters = false;
            if( !m_deferred_subtile_tiles.empty() || !m_deferred_subtile_critters.empty() ) {
                m_cur_bounds = nullptr;
                m_cur_tint_sprites = nullptr;
                m_cur_tint = nullptr;
                struct deferred_subtile_item {
                    const deferred_subtile_tile *src = nullptr;
                    const tile_render_info::sprite::subtile_vpart_entry *entry = nullptr;
                    int z_order = 0;
                };
                std::vector<deferred_subtile_item> non_roof_items;
                std::vector<deferred_subtile_item> roof_items;
                for( const deferred_subtile_tile &dt : m_deferred_subtile_tiles ) {
                    const tile_render_info::sprite &cap =
                        std::get<tile_render_info::sprite>( dt.tile->var );
                    for( const tile_render_info::sprite::subtile_vpart_entry &entry : cap.subtile_vparts ) {
                        if( entry.is_roof ) {
                            roof_items.push_back( { &dt, &entry, subtile_vpart_z_order( entry ) } );
                        } else {
                            non_roof_items.push_back( { &dt, &entry, subtile_vpart_z_order( entry ) } );
                        }
                    }
                }
                const auto sort_vparts = []( const deferred_subtile_item & a,
                const deferred_subtile_item & b ) {
                    if( a.z_order != b.z_order ) {
                        return a.z_order < b.z_order;
                    }
                    return a.entry->sort_y < b.entry->sort_y;
                };
                std::stable_sort( non_roof_items.begin(), non_roof_items.end(), sort_vparts );
                std::stable_sort( roof_items.begin(), roof_items.end(), sort_vparts );

                std::map<tripoint_bub_ms, int> subtile_heights;
                const auto draw_vpart_layers = [this, &subtile_heights](
                const std::vector<deferred_subtile_item> &items, bool roof ) {
                    for( size_t first = 0; first < items.size(); ) {
                        size_t last = first + 1;
                        while( last < items.size() && items[last].z_order == items[first].z_order ) {
                            ++last;
                        }
                        // Background pads stay below every foreground on their own layer.
                        for( const subtile_vpart_pass pass : {
                                 subtile_vpart_pass::background, subtile_vpart_pass::foreground
                             } ) {
                            for( size_t i = first; i < last; ++i ) {
                                const deferred_subtile_item &it = items[i];
                                m_cur_tile = it.src->tile;
                                const tripoint_bub_ms &pos = it.src->tile->view.pos;
                                int h3d = it.src->height_3d;
                                const auto hit = subtile_heights.find( pos );
                                if( roof && hit != subtile_heights.end() ) {
                                    h3d = std::max( h3d, hit->second );
                                }
                                if( draw_subtile_vpart_entry( *it.entry, pos, it.src->ll, h3d, pass ) &&
                                    !roof && pass == subtile_vpart_pass::foreground ) {
                                    auto [iter, inserted] = subtile_heights.emplace( pos, h3d );
                                    if( !inserted ) {
                                        iter->second = std::max( iter->second, h3d );
                                    }
                                }
                            }
                        }
                        first = last;
                    }
                };
                draw_vpart_layers( non_roof_items, false );
                std::stable_sort( m_deferred_subtile_critters.begin(),
                                  m_deferred_subtile_critters.end(),
                []( const deferred_subtile_critter & a, const deferred_subtile_critter & b ) {
                    return a.sort_y < b.sort_y;
                } );
                m_cur_tile = nullptr;
                for( deferred_subtile_critter &c : m_deferred_subtile_critters ) {
                    if( c.inside_subtile ) {
                        int h3d = c.height_3d;
                        const auto hit = subtile_heights.find( c.pos );
                        if( hit != subtile_heights.end() ) {
                            h3d = std::max( h3d, hit->second );
                        }
                        draw_critter_at( c.pos, c.ll, h3d, c.invisible );
                    }
                }
                draw_vpart_layers( roof_items, true );
                m_cur_tile = nullptr;
                for( deferred_subtile_critter &c : m_deferred_subtile_critters ) {
                    if( !c.inside_subtile ) {
                        draw_critter_at( c.pos, c.ll, c.height_3d, c.invisible );
                    }
                }
                m_deferred_subtile_tiles.clear();
                m_deferred_subtile_critters.clear();
            }
            m_collecting_glide_critters = prev_collecting_glide;
            // --- Per-z-level deferred critter flush ---
            // A small subset of animating critters defer to here: only those whose
            // sprite is pushed DOWN/south this frame (see draw_critter_at), because the
            // southern row that would overdraw them is painted later. Redraw them on top
            // of this z-level's terrain, but BEFORE the next z-level paints its
            // fog/shadow overlay (flushing once after the whole z-loop would let a
            // lower-level animation punch through the inter-z shadow layer). Pure
            // east/west glides and upward motion are NOT deferred — they draw in place
            // during the row loop and keep natural painter occlusion (tall terrain and
            // creatures to the south correctly cover them). All entries collected during
            // this level's row loop belong to this level, so this drains them.
            if( m_collecting_glide_critters && !m_deferred_glide_critters.empty() ) {
                m_collecting_glide_critters = false;
                for( deferred_glide_critter &c : m_deferred_glide_critters ) {
                    draw_critter_at( c.pos, c.ll, c.height_3d, c.invisible );
                }
                m_deferred_glide_critters.clear();
                m_collecting_glide_critters = true;
            }
            m_deferring_subtile_pass = true;
            cur_zlevel += 1;
        }

        // Paint visible upper wall faces after the ordinary levels, using the
        // same Z stacking and row order. This pass is terrain-only by design.
        m_zlev_tint_bound = false;
        for( ; is_isometric() && cur_zlevel <= here.max_z() && !draw_aborted; ++cur_zlevel ) {
            const int dz = cur_zlevel - center.z();
            const half_open_rectangle<point> range = is_isometric()
                    ? get_window_any_tile_range( { width, height }, dz )
                    : top_any_tile_range;
            lit_ground_dy = divide_round_down( -dz * zlevel_height * tile_width,
                                               tileset_ptr->get_tile_width() );
            lit_level_height_3d = dz * zlevel_height;
            for( int row = range.p_min.y; row < range.p_max.y && !draw_aborted; ++row ) {
                if( renderer_should_abort_frame() || command_frame.order().cancelled() ) {
                    draw_aborted = true;
                    break;
                }
                draw_points_cache_t::row_vec &points = upper_wall_points_[cur_zlevel][row];
                for( const std::size_t index : points.sprite_indices() ) {
                    tile_render_info &p = points[index];
                    const tile_render_info::sprite &var = std::get<tile_render_info::sprite>( p.var );
                    p.scratch.height_3d = dz * zlevel_height;
                    m_cur_tile = &p;
                    m_cur_bounds = nullptr;
                    m_cur_tint_sprites = nullptr;
                    m_cur_tint = nullptr;
                    draw_terrain( p.view.pos, var.ll, p.scratch.height_3d, var.invisible );
                }
            }
        }
        m_cur_tile = nullptr;
        m_cur_bounds = nullptr;
        m_cur_tint_sprites = nullptr;
        m_cur_tint = nullptr;
        m_collecting_glide_critters = false;
        m_deferred_glide_critters.clear();
        m_deferring_subtile_pass = false;
        m_deferred_subtile_tiles.clear();
        m_deferred_subtile_critters.clear();
    }
    m_zlev_tint_bound = false;
    // The prompt redraws the UI, so it must run outside every render target scope
    if( invalid_silhouette_sprite ) {
        debugmsg( "tileset %s has no silhouette for sprite %d", tileset_ptr->get_tileset_id(),
                  *invalid_silhouette_sprite );
    }

    if( smooth_lighting_active ) {
        smooth_lighting_active = false;
        if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
            vp->end_lit();
        }
    }

    // An ordinary frame has no preview counts; avoid walking every tile.
    if( !monster_override.empty() ) {
        // display number of monsters to spawn in mapgen preview
        for( int row = top_any_tile_range.p_min.y; row < top_any_tile_range.p_max.y; row ++ ) {
            auto *points = draw_points_cache_.tiles[center.z()].find( row );
            if( !points ) {
                continue;
            }
            for( const std::size_t index : points->sprite_indices() ) {
                const tile_render_info &p = ( *points )[index];
                const auto mon_override = monster_override.find( p.view.pos );
                if( mon_override != monster_override.end() ) {
                    const int count = std::get<1>( mon_override->second );
                    const bool more = std::get<2>( mon_override->second );
                    if( count > 1 || more ) {
                        std::string text = "x" + std::to_string( count );
                        if( more ) {
                            text += "+";
                        }
                        overlay_strings.emplace( player_to_screen( p.view.pos.xy() ) + half_tile,
                                                 formatted_text( text, catacurses::red,
                                                         direction::NORTH ) );
                    }
                }
            }
        }
    }
    // tile overrides are already drawn in the previous code
    void_radiation_override();
    void_terrain_override();
    void_furniture_override();
    void_graffiti_override();
    void_trap_override();
    void_field_override();
    void_item_override();
    void_vpart_override();
    void_monster_override();

    // Map memory is no longer written here: the sim-side map::update_map_memory
    // pass (run in do_turn) is now the sole writer, so the tiles draw path is
    // pure-read.

    // cursors, targeting, hit effects, weather and scrolling text draw over
    // the map whatever its light
    if( smooth_lighting_active ) {
        smooth_lighting_active = false;
        if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
            vp->end_lit();
        }
    }

    in_animation = do_draw_explosion || do_draw_custom_explosion ||
                   has_explosion_light_anim() ||
                   has_bullet_anim() ||
                   do_draw_bullet || do_draw_hit || do_draw_line ||
                   do_draw_cursor || do_draw_highlight || do_draw_weather ||
                   do_draw_sct || do_draw_zones || do_draw_async_anim ||
                   has_sct() || has_highlight();

    draw_footsteps_frame( center );
    if( in_animation ) {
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
    } else if( you.view_offset != tripoint_rel_ms::zero && !you.in_vehicle ) {
        // check to see if player is located at ter
        draw_from_id_string( "cursor", TILE_CATEGORY::NONE, empty_string,
                             tripoint_bub_ms( g->ter_view_p.xy(), center.z() ), 0, 0, lit_level::LIT,
                             false );
    }
    if( you.controlling_vehicle ) {
        std::optional<tripoint_rel_ms> indicator_offset = g->get_veh_dir_indicator_location( true );
        if( indicator_offset ) {
            draw_from_id_string( "cursor", TILE_CATEGORY::NONE, empty_string,
                                 tripoint_bub_ms( you.pos_bub().xy(), center.z() ) + indicator_offset->xy(),
                                 0, 0, lit_level::LIT, false );
        }
    }

    // Draw gamepad direction indicator
    if( gamepad::is_active() ) {
        gamepad::direction dir = gamepad::get_left_stick_direction();
        if( dir != gamepad::direction::NONE ) {
            tripoint offset = gamepad::direction_to_offset( dir );
            tripoint_bub_ms indicator_pos = you.pos_bub() + tripoint_rel_ms( offset.x, offset.y, 0 );
            draw_from_id_string( "cursor", TILE_CATEGORY::NONE, empty_string,
                                 tripoint_bub_ms( indicator_pos.xy(), center.z() ),
                                 0, 0, lit_level::LIT, false );
        }
    }

    RenderSetClipRect( renderer, nullptr );
    // Unbind any GPU render state held across sprite batches so ImGui or the
    // next-frame draws see clean state. On flush failure the bind boundary
    // forbids a target switch: abort the unbind, latch recovery, and throw.
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            draw_scope.abort_unbind();
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw: variant_pass flush failed at end of frame; renderer in undefined state" );
        }
    }
}

void cata_tiles::set_draw_cache_dirty()
{
    draw_cache_state_.dirty = true;
}

void cata_tiles::draw_minimap( const point &dest, const tripoint_bub_ms &center, int width,
                               int height, const bool force_scale_to_fit )
{
    minimap->set_type( is_isometric() ? pixel_minimap_type::iso : pixel_minimap_type::ortho );
    minimap->draw( SDL_Rect{ dest.x, dest.y, width, height }, center, force_scale_to_fit );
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

void cata_tiles::reset_snow_texture()
{
    snow_texture.reset();
    tried_snow_texture = false;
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

std::optional<smooth_lighting::lit_failure> smooth_lightmap::fill( const map &here,
        const smooth_lighting::lightmap_fill_settings &settings, const int min_z, const int max_z )
{
    keys_.begin_frame( settings );
    extent_ = { settings.area, min_z, max_z };
    const avatar &u = get_avatar();
    for( int z = min_z; z <= max_z; ++z ) {
        const level_cache &ch = here.access_cache( z );
        const smooth_lighting::layer_inputs inputs{ ch.lightmap_generation, ch.visibility_generation,
                here.seen_generation(), u.aim_generation(),
                ( u.recoil < MAX_RECOIL ) &&u.last_target_pos.has_value() };
        if( !keys_.needs_fill( z, inputs ) ) {
            continue;
        }
        smooth_lighting::encode_lightmap_layer( here, z, settings, scratch_ );
        const int layer = z + OVERMAP_DEPTH;
        std::vector<smooth_lighting::lightmap_texel> &uploaded = uploaded_[layer];
        if( scratch_ != uploaded ) {
            // per tile sampling never reads the reach masks, so only the light
            // columns go up
            const SDL_Rect rect = { 0, layer * MAPSIZE_Y,
                                    settings.masks ? smooth_lighting::lightmap_width : smooth_lighting::reach_column,
                                    MAPSIZE_Y
                                  };
            if( !UpdateTexture( texture_, &rect, scratch_.data(), smooth_lighting::lightmap_width * 4 ) ) {
                // texture might contain some of the new texels
                uploaded.clear();
                keys_.forget( z );
                return smooth_lighting::lit_failure::upload;
            }
            uploaded.swap( scratch_ );
        }
        keys_.mark_filled( z, inputs );
    }
    return std::nullopt;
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

// the shader boundary is unsafe: latch recovery and leave the frame, as
// draw_sprite_at does on begin_result::abort_frame
[[noreturn]] static void abort_lit_frame()
{
    display_buffer_scope_signal_recovery_required();
    throw std::runtime_error(
        "cata_tiles::begin_smooth_lighting: variant_pass left renderer in undefined shader-state bind" );
}

void cata_tiles::note_lighting_status( const smooth_lighting::lighting_status s )
{
    if( s != lighting_status_ ) {
        DebugLog( D_INFO, DC_ALL ) << "smooth lighting: " << smooth_lighting::to_string( s );
        lighting_status_ = s;
    }
}

bool cata_tiles::begin_smooth_lighting( const visibility_variables &cache,
                                        const half_open_rectangle<point> &fill_area, const int min_z, const int max_z )
{
    using smooth_lighting::lighting_status;
    smooth_lighting_active = false;
    const std::string &mode = get_option<std::string>( "LIGHTING_MODE" );
    if( mode == "classic" || get_map().z_origin() != 0 ) {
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
        if( failures.fail( f ) ) {
            DebugLog( D_ERROR, DC_ALL ) << "smooth lighting off until the renderer is rebuilt: "
                                        << smooth_lighting::to_string( f );
            note_lighting_status( lighting_status::classic_failed );
        } else {
            note_lighting_status( lighting_status::classic_this_frame );
        }
        return false;
    };
    if( const std::optional<smooth_lighting::lit_failure> f = lightmap->ensure_texture( renderer ) ) {
        return fail_frame( *f );
    }
    cata_shader::lit_frame frame;
    frame.lightmap = lightmap->texture();
    frame.memory = memory_look_from_options( vp->active_memory_preset() );
    frame.blend_memory = get_option<bool>( "LIGHTING_MEMORY_BLEND" );
    frame.per_tile = mode == "smooth";
    frame.iso = is_isometric();
    frame.night_vision = nv_goggles_activated && get_option<bool>( "NV_GREEN_TOGGLE" );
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
    smooth_lighting::lightmap_fill_settings settings;
    settings.area = fill_area;
    settings.vision_threshold = cache.vision_threshold;
    settings.tint = !tint_overlay_disabled();
    settings.masks = mode == "smooth_filtered";
    if( const std::optional<smooth_lighting::lit_failure> f = lightmap->fill( get_map(), settings,
            std::max( min_z, -OVERMAP_DEPTH ), std::min( max_z, OVERMAP_HEIGHT ) ) ) {
        // stale texels would shade wrong, so this frame draws classic
        vp->end_lit();
        return fail_frame( *f );
    }
    failures.succeed();
    lit_extent = lightmap->extent();
    smooth_lighting_active = true;
    lit_per_tile = frame.per_tile;
    note_lighting_status( frame.per_tile ? lighting_status::smooth : lighting_status::smooth_filtered );
    return true;
}

smooth_lighting::lit_quad_params cata_tiles::prepare_lit_sprite( const texture &tex,
        const SDL_Rect &dst,
        const smooth_lighting::quarter_turn turn,
        const CataFlipMode flip, const tripoint_bub_ms &pos, const point &anchor,
        const bool standing )
{
    SDL_Texture *const atlas = tex.get_texture_ptr().get();
    const SDL_Rect &src = tex.get_source_rect();
    // vertex colors address the light map by this cell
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

point cata_tiles::get_window_base_tile_counts(
    const point &size, const point &tile_size, const bool iso )
{
    if( iso ) {
        //  |---sx---|
        //  w        |
        //  ~
        //         1\  }h
        //  /\/\/\/\2\ --
        //  \/\/\/\3\/  |
        //  /\/\/\/\4\  sy
        //  \/\/\/\5\/  |
        //  /\/\/\/\6\ --
        //
        // The rhombuses above represent the basic tiles excluding any extra
        // pixel that represents things in the z direction. `w = tile_width / 2`
        // is half basic tile width and `h = tile_width / 4` is half basic tile
        // height. `tile_height` is unrelated to and can be large than the basic
        // tile height `tile_width / 2`.
        //
        // There is no strict requirement about the exact position of pixels
        // in a sprite, except that the basic tiles should be able to densely
        // tile the screen area, and any extra pixels should only be used to
        // represent the z direction because they will be occluded by sprites in
        // the next row and occlude sprites in the previous row.
        //
        // Only the area from (0, 0) to (tile_width, tile_width / 2) is
        // considered when checking which tiles are on-screen, and the exact
        // position of pixels is disregarded. The numbers in the figure above
        // denote the first to the last drawn cells in the vertical direction.
        // Therefore, we can see that,
        //
        // cols = 1 + divide_round_up(sx, w)
        // rows = 1 + divide_round_up(sy, h)
        // ||
        // \/
        const int columns = divide_round_up( size.x * 2, tile_size.x ) + 1;
        const int rows = divide_round_up( size.y * 4, tile_size.x ) + 1;
        return point( columns, rows );
    } else {
        // Only the area from (0, 0) to (tile_width, tile_height) is considered
        // when checking which tiles are on-screen.
        const int columns = divide_round_up( size.x, tile_size.x );
        const int rows = divide_round_up( size.y, tile_size.y );
        return point( columns, rows );
    }
}

point cata_tiles::get_window_base_tile_counts( const point &size ) const
{
    return get_window_base_tile_counts(
               size, point( tile_width, tile_height ), is_isometric() );
}

half_open_rectangle<point> cata_tiles::get_window_any_tile_range(
    const point &size, const int z ) const
{
    // (following comments in get_window_base_tile_counts)
    //
    // Based on the maximum tile extent, these ensure that any tile that can be
    // possibly on screen is included in the range.
    if( is_isometric() ) {
        // z-level below => negative z_height => smaller row_beg and row_end
        const int z_height = zlevel_height * z;
        const int col_beg = divide_round_down( ( tile_width - max_tile_extent.p_max.x ) * 2,
                                               tile_width );
        const int col_end = divide_round_up( ( size.x - max_tile_extent.p_min.x ) * 2,
                                             tile_width ) + 1;
        const int row_beg = divide_round_down( ( z_height + tile_height
                                               - max_tile_extent.p_max.y ) * 4,
                                               tile_width );
        // The difference between the default sprite height `tile_height` and
        // base tile height `tile_width / 2` should be added to the tile extent
        // here. Because `player_to_screen` shifts the sprite up by this extra
        // height, it means this extra height should be subtracted from the
        // minimum extent.
        // (sy + zh - miny + th - tw / 2) / (tw / 4) + 1 =>
        const int row_end = divide_round_up( ( size.y + z_height
                                               - max_tile_extent.p_min.y + tile_height ) * 4,
                                             tile_width ) - 1;
        return { { col_beg, row_beg }, { col_end, row_end } };
    } else {
        const int col_beg = divide_round_down( tile_width - max_tile_extent.p_max.x, tile_width );
        const int col_end = divide_round_up( size.x - max_tile_extent.p_min.x, tile_width );
        const int row_beg = divide_round_down( tile_height - max_tile_extent.p_max.y, tile_height );
        const int row_end = divide_round_up( size.y - max_tile_extent.p_min.y, tile_height );
        return { { col_beg, row_beg }, { col_end, row_end } };
    }
}

half_open_rectangle<point> cata_tiles::get_window_full_base_tile_range( const point &size ) const
{
    if( is_isometric() ) {
        // (following comments in get_window_base_tile_counts)
        //
        // Only the area from (0, 0) to (tile_width, tile_width / 2) is
        // considered when checking which tiles are fully on-screen, and the
        // exact position of pixels is disregarded. In the figure above, as
        // opposed to 1-6, only 2-5 are fully shown on-screen. Therefore, we can
        // see that,
        //
        // cols = divide_round_down(sx, w) - 1
        // rows = divide_round_down(sy, h) - 1
        // ||
        // \/
        const int columns = divide_round_down( size.x * 2, tile_width ) - 1;
        const int rows = divide_round_down( size.y * 4, tile_width ) - 1;
        //NOLINTNEXTLINE(cata-use-named-point-constants): the name would be confusing here (screen 'NSWE' are not map NSWE)
        return { { 1, 1 }, { columns + 1, rows + 1 } };
    } else {
        // Only the area from (0, 0) to (tile_width, tile_height) is considered
        // when checking which tiles are fully on-screen.
        const int columns = divide_round_down( size.x, tile_width );
        const int rows = divide_round_down( size.y, tile_height );
        return { point::zero, { columns, rows } };
    }
}

std::optional<point_bub_ms> cata_tiles::tile_to_player(
    const point &colrow, const point_bub_ms &o, const point &base_tile_cnt,
    const bool iso )
{
    if( iso ) {
        // (following comments in get_window_base_tile_counts)
        //
        // Based on the screen tile pattern, the player position can be calculated
        // from the column and row numbers as follows
        if( modulo( colrow.y - base_tile_cnt.y / 2, 2 )
            != modulo( colrow.x - base_tile_cnt.x / 2, 2 ) ) {
            return std::nullopt;
        }
        return o + point_rel_ms {
            divide_round_down( colrow.x - colrow.y - base_tile_cnt.x / 2
                               + base_tile_cnt.y / 2, 2 ),
            divide_round_down( colrow.y + colrow.x - base_tile_cnt.y / 2
                               - base_tile_cnt.x / 2, 2 ),
        };
    } else {
        return point_rel_ms( colrow ) + o;
    }
}

std::optional<point> cata_tiles::tile_to_player( const point &colrow ) const
{
    std::optional<point_bub_ms> ret = tile_to_player(
                                          colrow, point_bub_ms( o ),
                                          point( screentile_width, screentile_height ), is_isometric() );
    if( ret.has_value() ) {
        return ret.value().raw();
    } else {
        return std::nullopt;
    }
}

point cata_tiles::player_to_tile( const point_bub_ms &pos ) const
{
    // (calculate the screen position according to cata_tiles::tile_to_player)
    if( is_isometric() ) {
        // (division rounded down):
        //
        // pos.x = ( col - row - sx / 2 + sy / 2 ) / 2 + o.x;
        // pos.y = ( row + col - sy / 2 - sx / 2 ) / 2 + o.y;
        // ( col - sx / 2 ) % 2 = ( row - sy / 2 ) % 2
        // ||
        // \/
        const int col = pos.y() + pos.x() + screentile_width / 2 - o.y - o.x;
        const int row = pos.y() - pos.x() + screentile_height / 2 - o.y + o.x;
        return { col, row };
    } else {
        return pos.raw() - o;
    }
}

// Map a 0..1 linear glide progress to the horizontal fraction travelled toward
// the destination (0 = old tile, 1 = new tile). May leave [0,1] to overshoot.
static float move_anim_eased( cata_tiles::move_anim_curve curve, float t )
{
    t = std::clamp( t, 0.0f, 1.0f );
    switch( curve ) {
        case cata_tiles::move_anim_curve::smooth:
        case cata_tiles::move_anim_curve::parabola:
            // smoothstep: ease in and out.
            return t * t * ( 3.0f - 2.0f * t );
        case cata_tiles::move_anim_curve::leap: {
            // easeInBack: a subtle backward anticipation, a long hang near the
            // origin, then a quick rush to the destination. A small overshoot
            // coefficient keeps the back-step slight (~1% of a tile) and elegant.
            constexpr float s = 0.6f;
            return t * t * ( ( s + 1.0f ) * t - s );
        }
    }
    return t;
}

// Vertical hop fraction (0 = on the ground, 1 = peak height) for the configured
// curve. Smooth has no hop.
static float move_anim_hop( cata_tiles::move_anim_curve curve, float t )
{
    t = std::clamp( t, 0.0f, 1.0f );
    switch( curve ) {
        case cata_tiles::move_anim_curve::smooth:
            return 0.0f;
        case cata_tiles::move_anim_curve::parabola:
            // Symmetric arc, peaking mid-glide.
            return 4.0f * t * ( 1.0f - t );
        case cata_tiles::move_anim_curve::leap: {
            // Physical jump: a fast launch that eases into the apex, a long hang
            // at the top, then a short gravity-accelerated fall that lands hard.
            constexpr float rise_end = 0.22f;
            constexpr float fall_start = 0.78f;
            if( t < rise_end ) {
                const float s = t / rise_end;
                // ease-out: quick launch, velocity settling to zero at the apex.
                return s * ( 2.0f - s );
            } else if( t < fall_start ) {
                return 1.0f;
            } else {
                const float s = ( t - fall_start ) / ( 1.0f - fall_start );
                // gravity: hangs a moment, then accelerates down for a snappy landing.
                return 1.0f - s * s;
            }
        }
    }
    return 0.0f;
}

// "Got hit" bounce height fraction (0 = on the ground, 1 = peak) over 0..1
// progress: a quick pop up that eases into the apex, then a gravity-accelerated
// fall that lands hard. Same design language as the leap move curve.
static float hit_anim_bounce( float t )
{
    t = std::clamp( t, 0.0f, 1.0f );
    constexpr float rise_end = 0.35f;
    if( t < rise_end ) {
        const float s = t / rise_end;
        // ease-out: fast launch settling to zero velocity at the apex.
        return s * ( 2.0f - s );
    } else {
        const float s = ( t - rise_end ) / ( 1.0f - rise_end );
        // gravity: accelerates downward for a snappy landing.
        return 1.0f - s * s;
    }
}

// Displacement fraction (0 = at rest, 1 = peak offset) for a "lunge out and back"
// motion over 0..1 progress, shared by the hit knockback and the attack lunge: a
// fast push out to the peak near the start, then an ease back to rest. Peaks at
// ~30% progress so the recoil reads as a sharp jab.
static float lunge_out_and_back( float t )
{
    t = std::clamp( t, 0.0f, 1.0f );
    constexpr float out_end = 0.3f;
    if( t < out_end ) {
        const float s = t / out_end;
        // ease-out push to the peak.
        return s * ( 2.0f - s );
    } else {
        const float s = ( t - out_end ) / ( 1.0f - out_end );
        // smoothstep ease back to rest.
        return 1.0f - s * s * ( 3.0f - 2.0f * s );
    }
}

effect_handle cata_tiles::start_creature_move_anim( const tripoint_abs_ms &from_abs,
        const tripoint_abs_ms &to_abs, bool is_player )
{
    if( !get_option<bool>( "CREATURE_MOVE_ANIM" ) ) {
        return 0;
    }
    // The avatar's glide is additionally gated on the separate player option.
    if( is_player && !get_option<bool>( "PLAYER_MOVE_ANIM" ) ) {
        return 0;
    }
    const tripoint_rel_ms d = from_abs - to_abs;
    // A no-op "move" to the same tile happens when game::update_map re-sets the
    // player's position after a real step (to re-express it post map-shift). Must
    // NOT erase the glide the real move just registered, or the player never
    // animates. Leave any in-flight animation untouched.
    if( d.x() == 0 && d.y() == 0 && d.z() == 0 ) {
        return 0;
    }
    // Snap z-changes and teleports (jumps further than one tile): drop any stale
    // animation at the destination so the sprite appears instantly.
    if( d.z() != 0 || std::abs( d.x() ) > 1 || std::abs( d.y() ) > 1 ) {
        m_creature_anims.erase( to_abs );
        return 0;
    }

    const float total_ms = std::max( 1, get_option<int>( "CREATURE_MOVE_ANIM_TIME" ) );

    creature_move_anim anim;
    anim.delta_tiles = point( d.x(), d.y() );
    anim.progress = 0.0f;
    anim.per_ms = 1.0f / total_ms;
    const std::string curve_opt = get_option<std::string>( "CREATURE_MOVE_ANIM_CURVE" );
    if( curve_opt == "parabola" ) {
        anim.curve = move_anim_curve::parabola;
    } else if( curve_opt == "leap" ) {
        anim.curve = move_anim_curve::leap;
    } else {
        anim.curve = move_anim_curve::smooth;
    }
    // New animation overwrites any prior one for this creature and plays from 0.
    // If a glide was already in flight to this tile, drop its stale handle.
    if( auto old = m_creature_anims.find( to_abs ); old != m_creature_anims.end() ) {
        m_handle_index.erase( old->second.handle );
    }
    m_creature_anims[to_abs] = anim;
    const effect_handle h = alloc_handle( effect_kind::creature_move );
    m_creature_anims[to_abs].handle = h;
    return h;
}

void cata_tiles::advance_creature_move_anims()
{
    if( m_creature_anims.empty() && m_creature_hit_anims.empty() &&
        m_creature_attack_anims.empty() ) {
        m_creature_anim_last_ms.reset();
        return;
    }
    const int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now().time_since_epoch() ).count();
    if( !m_creature_anim_last_ms ) {
        m_creature_anim_last_ms = now_ms;
        return;
    }
    const int64_t dt_raw = now_ms - *m_creature_anim_last_ms;
    m_creature_anim_last_ms = now_ms;
    if( dt_raw <= 0 ) {
        return;
    }
    // Clamp the step. Between registering an animation (progress 0) and the next
    // draw that actually shows it, an unbounded amount of wall-clock can elapse:
    // the rest of the turn is processed (monsters act, the map may shift and hit
    // disk) before control returns to the idle redraw loop. Advancing by that raw
    // gap would jump a freshly-started glide straight to its end, so the player
    // sees only the tail of the motion or nothing at all — the "doesn't trigger
    // reliably" symptom. Capping each step to ~one frame at the floor framerate
    // (15 FPS -> ~66ms) makes the glide start from near its beginning regardless
    // of how long the turn took, at the cost of the animation running slightly
    // longer in real time after a heavy turn (imperceptible, and self-corrects).
    constexpr int64_t max_step_ms = 1000 / 15;
    const int64_t dt = std::min( dt_raw, max_step_ms );
    map &here = get_map();
    for( auto it = m_creature_anims.begin(); it != m_creature_anims.end(); ) {
        it->second.progress += it->second.per_ms * static_cast<float>( dt );
        bool erase_this = it->second.progress >= 1.0f;
        if( !erase_this && !here.inbounds( here.get_bub( it->first ) ) ) {
            erase_this = true;
        }
        if( erase_this ) {
            m_handle_index.erase( it->second.handle );
            it = m_creature_anims.erase( it );
        } else {
            ++it;
        }
    }
    for( auto it = m_creature_hit_anims.begin(); it != m_creature_hit_anims.end(); ) {
        it->second.progress += it->second.per_ms * static_cast<float>( dt );
        bool erase_this = it->second.progress >= 1.0f;
        if( !erase_this && !here.inbounds( here.get_bub( it->first ) ) ) {
            erase_this = true;
        }
        if( erase_this ) {
            m_handle_index.erase( it->second.handle );
            it = m_creature_hit_anims.erase( it );
        } else {
            ++it;
        }
    }
    for( auto it = m_creature_attack_anims.begin(); it != m_creature_attack_anims.end(); ) {
        it->second.progress += it->second.per_ms * static_cast<float>( dt );
        bool erase_this = it->second.progress >= 1.0f;
        if( !erase_this && !here.inbounds( here.get_bub( it->first ) ) ) {
            erase_this = true;
        }
        if( erase_this ) {
            m_handle_index.erase( it->second.handle );
            it = m_creature_attack_anims.erase( it );
        } else {
            ++it;
        }
    }
}

effect_handle cata_tiles::start_creature_hit_anim( const tripoint_abs_ms &pos_abs,
        float damage_fraction,
        const point &dir_tiles, bool is_player )
{
    if( !get_option<bool>( "CREATURE_HIT_ANIM" ) ) {
        return 0;
    }
    if( is_player && !get_option<bool>( "PLAYER_HIT_ANIM" ) ) {
        return 0;
    }
    const float total_ms = std::max( 1, get_option<int>( "CREATURE_HIT_ANIM_TIME" ) );
    creature_hit_anim anim;
    anim.progress = 0.0f;
    anim.per_ms = 1.0f / total_ms;
    // Scale reaction magnitude by damage: 0% -> 0.1 tile, 100% -> 0.5 tile.
    const float frac = std::clamp( damage_fraction, 0.0f, 1.0f );
    anim.magnitude_tiles = 0.1f + 0.4f * frac;
    // Use horizontal knockback only when the option asks for it AND we have a
    // direction; otherwise fall back to the vertical bounce.
    const bool want_knockback = get_option<std::string>( "CREATURE_HIT_ANIM_CURVE" ) == "knockback";
    if( want_knockback && ( dir_tiles.x != 0 || dir_tiles.y != 0 ) ) {
        anim.dir_tiles = dir_tiles;
    } else {
        anim.dir_tiles = point::zero;
    }
    // Restart from the top if the creature is hit again mid-reaction.
    // If a hit reaction was already playing, drop its stale handle first.
    if( auto old = m_creature_hit_anims.find( pos_abs ); old != m_creature_hit_anims.end() ) {
        m_handle_index.erase( old->second.handle );
    }
    m_creature_hit_anims[pos_abs] = anim;
    const effect_handle h = alloc_handle( effect_kind::creature_hit );
    m_creature_hit_anims[pos_abs].handle = h;
    return h;
}

effect_handle cata_tiles::start_creature_attack_anim( const tripoint_abs_ms &pos_abs,
        const point &dir_tiles, bool is_player )
{
    if( !get_option<bool>( "CREATURE_ATTACK_ANIM" ) ) {
        return 0;
    }
    if( is_player && !get_option<bool>( "PLAYER_ATTACK_ANIM" ) ) {
        return 0;
    }
    if( dir_tiles.x == 0 && dir_tiles.y == 0 ) {
        return 0;
    }
    const float total_ms = std::max( 1, get_option<int>( "CREATURE_ATTACK_ANIM_TIME" ) );
    creature_attack_anim anim;
    anim.progress = 0.0f;
    anim.per_ms = 1.0f / total_ms;
    anim.dist_tiles = 0.5f;
    anim.dir_tiles = dir_tiles;
    // If an attack lunge was already playing, drop its stale handle first.
    if( auto old = m_creature_attack_anims.find( pos_abs ); old != m_creature_attack_anims.end() ) {
        m_handle_index.erase( old->second.handle );
    }
    m_creature_attack_anims[pos_abs] = anim;
    const effect_handle h = alloc_handle( effect_kind::creature_attack );
    m_creature_attack_anims[pos_abs].handle = h;
    return h;
}

const SDL_Texture_Ptr &cata_tiles::get_snow_texture()
{
    if( !tried_snow_texture ) {
        tried_snow_texture = true;
        const std::filesystem::path file = ( PATH_INFO::gfxdir() / "weather" /
                                             "snow_cover.png" ).get_unrelative_path();
        try {
            const SDL_Surface_Ptr surface = load_image( file.u8string().c_str() );
            if( surface->w == snow_sheet_width && surface->h == snow_sheet_height ) {
                snow_texture = CreateTextureFromSurface( renderer, surface );
                if( snow_texture ) {
                    SetTextureBlendMode( snow_texture, SDL_BLENDMODE_BLEND );
                    SDL_SetTextureScaleMode( snow_texture.get(), SDL_SCALEMODE_NEAREST );
                }
            } else {
                DebugLog( D_WARNING, D_GAME ) << "Invalid snow texture dimensions in " << file.u8string();
            }
        } catch( const std::exception &err ) {
            DebugLog( D_WARNING, D_GAME ) << err.what();
        }
    }
    return snow_texture;
}

SDL_Rect cata_tiles::snow_sprite( snow_cover depth, const point_abs_ms &pos )
{
    const int row = depth == snow_cover::deep ? 2 : depth == snow_cover::medium ? 1 : 0;
    const uint32_t x = pos.x();
    const uint32_t y = pos.y();
    const auto noise = []( uint32_t column, uint32_t line, uint32_t salt ) {
        uint32_t value = column * 0x9e3779b9u ^ line * 0x85ebca6bu ^ salt;
        value = ( value ^ ( value >> 16 ) ) * 0x7feb352du;
        value = ( value ^ ( value >> 15 ) ) * 0x846ca68bu;
        return value ^ ( value >> 16 );
    };
    // Neighboring tiles hash their shared edge to the same profile.
    constexpr uint32_t horizontal = 0x93282494u;
    constexpr uint32_t vertical = 0x51d7348du;
    const int edges = ( noise( x, y, horizontal ) & 1u ) |
                      ( ( noise( x + 1, y, vertical ) & 1u ) << 1 ) |
                      ( ( noise( x, y + 1, horizontal ) & 1u ) << 2 ) |
                      ( ( noise( x, y, vertical ) & 1u ) << 3 );
    const int rotation = noise( x, y, 0xa08f9e5du ) & 3u;
    return { edges * snow_tile_pixels, ( row * 4 + rotation ) *snow_tile_pixels,
             snow_tile_pixels, snow_tile_pixels };
}

point cata_tiles::player_to_screen( const point_bub_ms &pos ) const
{
    const point colrow = player_to_tile( pos );
    if( is_isometric() ) {
        // To ensure the first fully drawn basic tile (col or row = 1, according
        // to the definition in get_window_full_base_tile_range) starts at 0,
        return m_entity_draw_offset + op + point{
            // left = ( col - 1 ) * ( tw / 2.0 ) =>
            divide_round_down( ( colrow.x - 1 ) * tile_width, 2 ),
            // top = ( row - 1 ) * ( tw / 4.0 ) - th + tw / 2.0 =>
            // (shifted so that sprites with default height end at the basic height
            // of `tile_width / 4`)
            divide_round_down( ( colrow.y + 1 ) * tile_width, 4 ) - tile_height,
        };
    } else {
        return m_entity_draw_offset + op + point{ colrow.x * tile_width, colrow.y * tile_height };
    }
}

void cata_tiles::ensure_tint_mask_texture( const int w, const int h )
{
    // Reuse the existing texture if it's large enough; only reallocate when
    // the requested size exceeds the current allocation.
    if( tint_mask_tex && tint_mask_w >= w && tint_mask_h >= h ) {
        return;
    }
    // Grow to at least the requested size, rounding up to avoid frequent
    // reallocation for slightly varying sprite sizes.
    const int alloc_w = std::max( w, tint_mask_w );
    const int alloc_h = std::max( h, tint_mask_h );
    DebugLog( D_INFO, DC_ALL ) << "tint mask reallocation: " << tint_mask_w << "x" << tint_mask_h
                               << " -> " << alloc_w << "x" << alloc_h;
    tint_mask_tex = CreateTexture( renderer, SDL_PIXELFORMAT_ARGB8888,
                                   SDL_TEXTUREACCESS_TARGET, alloc_w, alloc_h );
    SetTextureBlendMode( tint_mask_tex, SDL_BLENDMODE_BLEND );
    tint_mask_w = alloc_w;
    tint_mask_h = alloc_h;
}

point_bub_ms cata_tiles::screen_to_player(
    const point &scr_pos, const point &tile_size,
    const point &win_size, const point_bub_ms &center,
    const bool iso )
{
    return screen_to_player_subtile( scr_pos, tile_size, win_size, center, iso ).first;
}

std::pair<point_bub_ms, point> cata_tiles::screen_to_player_subtile(
    const point &scr_pos, const point &tile_size,
    const point &win_size, const point_bub_ms &center,
    const bool iso )
{
    if( tile_size.x == 0 || tile_size.y == 0 ) {
        debugmsg( "tile_size is 0 in screen_to_player" );
        return { center, point( 3, 3 ) };
    }

    // `scr_pos` is the offset from the window origin
    const point base_tile = get_window_base_tile_counts( win_size, tile_size, iso );
    if( iso ) {
        const point colrow( divide_round_down( scr_pos.x * 2, tile_size.x ) + 1,
                            divide_round_down( scr_pos.y * 4, tile_size.x ) + 1 );
        const std::optional<point_bub_ms> player_1 = tile_to_player(
                    colrow, center, base_tile, iso );
        const std::optional<point_bub_ms> player_2 = tile_to_player(
                    //NOLINTNEXTLINE(cata-use-named-point-constants): the name would be confusing here (screen 'NSWE' are not map NSWE)
                    colrow + point( 1, 0 ), center, base_tile, iso );
        if( player_1.has_value() ) {
            const point pos_in_cell = scr_pos - point(
                                          divide_round_down( colrow.x * tile_size.x, 2 ),
                                          divide_round_down( ( colrow.y - 1 ) * tile_size.x, 4 ) );
            if( pos_in_cell.y * 2 <= -pos_in_cell.x ) {
                return { player_1.value() + point_rel_ms( 0, -1 ), point( 3, 3 ) };
            } else {
                return { player_1.value(), point( 3, 3 ) };
            }
        } else {
            const point pos_in_cell = scr_pos - point(
                                          divide_round_down( ( colrow.x - 1 ) * tile_size.x, 2 ),
                                          divide_round_down( ( colrow.y - 1 ) * tile_size.x, 4 ) );
            if( pos_in_cell.y * 2 <= pos_in_cell.x ) {
                return { player_2.value() + point_rel_ms( 0, -1 ), point( 3, 3 ) };
            } else {
                return { player_2.value() + point_rel_ms( -1, -1 ), point( 3, 3 ) };
            }
        }
    } else {
        const point colrow( divide_round_down( scr_pos.x, tile_size.x ),
                            divide_round_down( scr_pos.y, tile_size.y ) );
        const point_bub_ms tile = tile_to_player( colrow,
                                  center - point_rel_ms( win_size.x / tile_size.x / 2,
                                          win_size.y / tile_size.y / 2 ),
                                  base_tile, iso ).value();
        const point remainder( scr_pos.x - colrow.x * tile_size.x,
                               scr_pos.y - colrow.y * tile_size.y );
        const point subtile( std::clamp( remainder.x * 8 / tile_size.x, 0, 7 ),
                             std::clamp( remainder.y * 8 / tile_size.y, 0, 7 ) );
        return { tile, subtile };
    }
}

bool cata_tiles::draw_from_id_string( const std::string &id, const tripoint_bub_ms &pos,
                                      int subtile,
                                      int rota,
                                      lit_level ll, bool apply_night_vision_goggles )
{
    int nullint = 0;
    return cata_tiles::draw_from_id_string( id, TILE_CATEGORY::NONE, empty_string, pos, subtile,
                                            rota, ll, apply_night_vision_goggles, nullint, 0 );
}

bool cata_tiles::draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                      const std::string &subcategory, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles )
{
    int nullint = 0;
    return cata_tiles::draw_from_id_string( id, category, subcategory, pos, subtile, rota,
                                            ll, apply_night_vision_goggles, nullint, 0 );
}

bool cata_tiles::draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                      const std::string &subcategory, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles, int &height_3d, int intensity )
{
    return cata_tiles::draw_from_id_string( id, category, subcategory, pos, subtile, rota,
                                            ll, apply_night_vision_goggles, height_3d, intensity, "", point() );
}

bool cata_tiles::draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                      const std::string &subcategory, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles, int &height_3d )
{
    return cata_tiles::draw_from_id_string( id, category, subcategory, pos, subtile, rota,
                                            ll, apply_night_vision_goggles, height_3d, 0, "", point() );
}

bool cata_tiles::draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                      const std::string &subcategory, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles, int &height_3d,
                                      int intensity_level, const std::string &variant )
{
    return cata_tiles::draw_from_id_string( id, category, subcategory, pos, subtile, rota,
                                            ll, apply_night_vision_goggles, height_3d, intensity_level,
                                            variant, point() );
}

bool cata_tiles::draw_from_id_string( const std::string &id, TILE_CATEGORY category,
                                      const std::string &subcategory, const tripoint_bub_ms &pos,
                                      int subtile, int rota, lit_level ll,
                                      bool apply_night_vision_goggles, int &height_3d,
                                      int intensity_level, const std::string &variant,
                                      const point &offset )
{
    restore_on_out_of_scope<std::optional<color_grading_mask>> restore_mask( pending_color_grading_ );
    restore_on_out_of_scope<bool> restore_frozen( pending_frozen_fallback_ );
    if( category == TILE_CATEGORY::TERRAIN ) {
        const ter_str_id type( id );
        pending_color_grading_ = type.is_valid() ? type->color_grading : std::nullopt;
        pending_frozen_fallback_ = false;
    } else if( category == TILE_CATEGORY::FURNITURE ) {
        const furn_str_id type( id );
        pending_color_grading_ = type.is_valid() ? type->color_grading : std::nullopt;
        pending_frozen_fallback_ = false;
    }
    return cata_tiles::draw_from_id_string_internal( id, category, subcategory, pos, subtile, rota,
            ll, -1, apply_night_vision_goggles, height_3d, intensity_level,
            variant, offset );
}
bool cata_tiles::draw_from_id_string_internal( const std::string &id, const tripoint_bub_ms &pos,
        int subtile,
        int rota,
        lit_level ll, int retract, bool apply_night_vision_goggles, int &height_3d )
{
    return cata_tiles::draw_from_id_string_internal( id, TILE_CATEGORY::NONE, empty_string, pos,
            subtile,
            rota, ll, retract, apply_night_vision_goggles, height_3d, 0, "", point() );
}

std::optional<tile_lookup_res>
cata_tiles::find_tile_with_season( const std::string &id ) const
{
    const season_type season = season_of_year( calendar::turn );
    return tileset_ptr->find_tile_type_by_season( id, season );
}


std::string cata_tiles::find_bullet_sprite_id( const std::string &id, TILE_CATEGORY category )
{
    std::optional<tile_lookup_res> res = find_tile_looks_like( id, category, "" );
    return res ? res->id() : std::string{};
}

std::optional<tile_lookup_res>
cata_tiles::find_tile_looks_like( const std::string &id, TILE_CATEGORY category,
                                  const std::string &variant, const int looks_like_jumps_limit ) const
{
    if( lookup_frame_ ) {
        return lookup_frame_->find( id, category, variant, looks_like_jumps_limit );
    }
    // Bullet, overlay and overmap queries outside a terrain frame observe the
    // current bundle/season and never inherit a previous frame's cached miss.
    tile_lookup_frame query( tileset_ptr, season_of_year( calendar::turn ), false,
                             foliage_season_of_year( calendar::turn ) );
    return query.find( id, category, variant, looks_like_jumps_limit );
}

bool cata_tiles::find_overlay_looks_like( const bool male, const std::string &overlay,
        const std::string &variant, std::string &draw_id )
{
    bool exists = false;

    std::string looks_like;
    std::string over_type;

    if( string_starts_with( overlay, "worn_" ) ) {
        looks_like = overlay.substr( 5 );
        over_type = "worn_";
    } else if( string_starts_with( overlay, "wielded_" ) ) {
        looks_like = overlay.substr( 8 );
        over_type = "wielded_";
    } else {
        looks_like = overlay;
    }

    // Try to draw variants, then fall back to drawing the base
    // We can potentially do this twice for a variant of an active mutation
    for( int i = 0; i < 2; ++i ) {
        draw_id.clear();
        str_append( draw_id,
                    ( male ? "overlay_male_" : "overlay_female_" ), over_type, looks_like, "_var_",
                    variant );
        if( tileset_ptr->find_tile_type( draw_id ) ) {
            return true;
        }
        draw_id.clear();
        str_append( draw_id, "overlay_", over_type, looks_like, "_var_", variant );
        if( tileset_ptr->find_tile_type( draw_id ) ) {
            return true;
        }
        if( string_starts_with( looks_like, "mutation_active_" ) ) {
            looks_like = "mutation_" + looks_like.substr( 16 );
            continue;
        }
        break;
    }
    for( int cnt = 0; cnt < 10 && !looks_like.empty(); cnt++ ) {
        draw_id.clear();
        str_append( draw_id,
                    ( male ? "overlay_male_" : "overlay_female_" ), over_type, looks_like );
        if( tileset_ptr->find_tile_type( draw_id ) ) {
            exists = true;
            break;
        }
        draw_id.clear();
        str_append( draw_id, "overlay_", over_type, looks_like );
        if( tileset_ptr->find_tile_type( draw_id ) ) {
            exists = true;
            break;
        }
        if( string_starts_with( looks_like, "mutation_active_" ) ) {
            looks_like = "mutation_" + looks_like.substr( 16 );
            continue;
        }
        if( !item::type_is_defined( itype_id( looks_like ) ) ) {
            break;
        }
        const itype *new_it = item::find_type( itype_id( looks_like ) );
        looks_like = new_it->looks_like.str();
    }
    return exists;
}

void cata_tiles::set_disable_occlusion( const bool val )
{
    disable_occlusion = val;
}

static std::optional<texture_draw_data> make_texture_draw_data_3d( const texture *tile,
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
    SDL_Rect rect = tile->get_source_rect();

    int buf_w = 0;
    int buf_h = 0;
    SDL_PropertiesID props = SDL_GetTextureProperties( raw );
    if( props ) {
        buf_w = static_cast<int>( SDL_GetNumberProperty( props, SDL_PROP_TEXTURE_WIDTH_NUMBER, 0 ) );
        buf_h = static_cast<int>( SDL_GetNumberProperty( props, SDL_PROP_TEXTURE_HEIGHT_NUMBER, 0 ) );
    }

    std::pair<float, float> uv0{ rect.x / static_cast<float>( buf_w ), rect.y / static_cast<float>( buf_h ) };
    std::pair<float, float> uv1{ ( rect.x + rect.w ) / static_cast<float>( buf_w ), ( rect.y + rect.h ) / static_cast<float>( buf_h ) };

    return texture_draw_data{ raw, rect, uv0, uv1, tile->get_opaque_rect(),
                              tile->get_alpha_profile_3d() };
}

bool cata_tiles::resolve_sprite_layers_3d( const std::string &id, TILE_CATEGORY category,
        const tripoint_bub_ms &p, int subtile, int rota, bool force_rota,
        sprite_layers_3d &out, const std::string &variant,
        const std::optional<color_grading_mask> &mask, bool frozen_fallback )
{
    out = sprite_layers_3d{};
    // the variant joins the FIRST lookup (vehicle parts: vp_frame_wood ->
    // vp_frame, progressive tail-stripping inside find_tile_looks_like); the
    // multitile subtile re-resolution below drops it, as 2D does
    std::optional<tile_lookup_res> res = find_tile_looks_like( id, category, variant );
    if( !res ) {
        return false;
    }
    const bool was_multitile = res->tile().multitile;
    // draw_from_id_string_internal: a multitile with a matching subtile
    // re-resolves on the RESOLVED (looks_like/season) id — critical for tiles
    // that borrow another terrain's sprites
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
    const auto grade = [this, &mask, apply_frozen]( int index ) {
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
    // draw_from_id_string_internal zeroes rota on non-rotating tiles so plain
    // floors never rotate; vertical-face 3D callers opt out to keep their
    // straight "edge" convention
    int use_rota = rota < 0 ? 0 : rota;
    if( !force_rota && !ttype.rotates && category != TILE_CATEGORY::NONE &&
        category != TILE_CATEGORY::MONSTER ) {
        use_rota = 0;
    }
    unsigned int loc_rand = 0;
    if( ttype.fg.size() > 1 || ttype.bg.size() > 1 ) {
        loc_rand = sprite_variation::mix_seed( resolve_sprite_seed( get_map(), res->id(), category, p ) );
        if( ttype.animated ) {
            has_animated_tiles_ = true;
            const std::chrono::steady_clock::time_point now =
                std::chrono::steady_clock::now();
            const std::chrono::time_point<std::chrono::steady_clock, std::chrono::milliseconds>
            now_ms = std::chrono::time_point_cast<std::chrono::milliseconds>( now );
            int animation_frame = static_cast<int>( now_ms.time_since_epoch().count() / 17 );
            animation_frame += loc_rand;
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
                // draw_sprite_at: one sprite is rotated, not swapped for a variant
                out.fg_index = 0;
                out.rot4 = use_rota % 4;
            } else {
                // multiple orientation variants: pick by rota % size, no rotation
                out.fg_index = use_rota % static_cast<int>( fg->size() );
            }
            out.fg_sprite = ( *fg )[out.fg_index];
            out.fg = make_texture_draw_data_3d( grade( ( *fg )[out.fg_index] ),
                                                &out.fg_owner );
            out.fg_found = out.fg.has_value();
        }
    }
    if( const std::vector<int> *bg = ttype.bg.pick( loc_rand ) ) {
        out.bg_count = static_cast<int>( bg->size() );
        if( !bg->empty() ) {
            // a bg without manual rotations is never rotated (draw_sprite_at)
            out.bg_index = bg->size() == 1 ? 0 : use_rota % static_cast<int>( bg->size() );
            out.bg_sprite = ( *bg )[out.bg_index];
            out.bg = make_texture_draw_data_3d( grade( ( *bg )[out.bg_index] ),
                                                &out.bg_owner );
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
    // exactly the lookup 2D's draw_entity_with_overlays uses, shared rather
    // than copied so the 3D paper doll can never drift from 2D
    return find_overlay_looks_like( male, overlay, variant, draw_id );
}

bool cata_tiles::draw_from_id_string_internal( const std::string &id, TILE_CATEGORY category,
        const std::string &subcategory, const tripoint_bub_ms &pos,
        int subtile, int rota, lit_level ll, int retract,
        bool apply_night_vision_goggles, int &height_3d,
        int intensity_level, const std::string &variant,
        const point &offset )
{
    restore_on_out_of_scope<bool> restore_decided( m_anchor_decided );
    restore_on_out_of_scope<std::optional<smooth_lighting::light_anchor>> restore_anchor(
                m_shown_anchor );
    if( !m_anchor_decided ) {
        m_anchor_decided = true;
        // filtered lighting needs it, and the test seam records it
        const bool filtered = smooth_lighting_active && !lit_per_tile;
        m_shown_anchor = filtered || test_draw_light_log != nullptr ? default_light_anchor( category, id ) :
                         std::nullopt;
    }
    bool nv_color_active = apply_night_vision_goggles && get_option<bool>( "NV_GREEN_TOGGLE" );
    // If the ID string does not produce a drawable tile
    // it will revert to the "unknown" tile.
    // The "unknown" tile is one that is highly visible so you kinda can't miss it :D

    const tile_type *tt = nullptr;
    std::optional<tile_lookup_res> res;

    // translate from player-relative to screen relative tile position
    const point screen_pos = player_to_screen( pos.xy() );

    if( retract < 0 && ( prevent_occlusion_transp || prevent_occlusion_retract ) ) {
        if( prevent_occlusion == 0 || disable_occlusion ) {
            retract = 0;
        } else if( prevent_occlusion == 1 ) {
            retract = 100;
        } else {
            // Squared-distance fast path. The retract value saturates to 100 for
            // tiles at or inside d_min and to 0 for tiles at or beyond d_max; only
            // tiles in the annulus between the two need the real euclidean distance
            // for interpolation. Comparing squared distances lets us skip the
            // per-tile std::sqrt for the common case (most visible tiles are clearly
            // outside d_max -> retract 0). Thresholds are read fresh here (not cached
            // at frame start) so option/tileset changes take effect immediately.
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
            // Squared-distance fast path, valid only for well-ordered
            // non-negative thresholds (d_min >= 0 && d_max > d_min) — the normal
            // runtime config. Squaring preserves ordering only for non-negative
            // operands, and d_max > d_min guarantees the interpolation slope is
            // 1/(d_max-d_min) (never the d_range<=0 step branch). Under those
            // constraints this is exactly equivalent to the original formula but
            // skips the per-tile std::sqrt outside the [d_min,d_max] annulus
            // (most visible tiles sit beyond d_max -> retract 0). Any other
            // threshold config (negative, inverted, or the disabled default
            // d_min=-1,d_max=0) falls through to the unchanged original formula.
            if( d_min >= 0.0f && d_max > d_min ) {
                const float d_min_sq = d_min * d_min;
                const float d_max_sq = d_max * d_max;
                if( dist_sq <= d_min_sq ) {
                    retract = 100;
                } else if( dist_sq >= d_max_sq ) {
                    retract = 0;
                } else {
                    const float distance = std::sqrt( dist_sq );
                    retract = static_cast<int>( 100.0 * ( 1.0 - std::clamp( ( distance - d_min ) /
                                                          ( d_max - d_min ), 0.0f, 1.0f ) ) );
                }
            } else {
                const float distance = std::sqrt( dist_sq );
                const float d_range = d_max - d_min;
                const float d_slope = d_range <= 0.0f ? 100.0 : 1.0 / d_range;
                retract = static_cast<int>( 100.0 * ( 1.0 - std::clamp( ( distance - d_min ) * d_slope, 0.0f,
                                                      1.0f ) ) );
            }
        }

        // Adding to the id like this breaks the fragile string handling that vision level uses for looks_like.
        if( prevent_occlusion_transp && retract > 0 && category != TILE_CATEGORY::OVERMAP_VISION_LEVEL ) {
            res = find_tile_looks_like( id + "_transparent", category, variant );
            if( res ) {
                tt = &res -> tile();
            }
        }
    }

    // check if there is an available intensity tile and if there is use that instead of the basic tile
    // this is only relevant for fields
    if( intensity_level > 0 ) {
        res = find_tile_looks_like( id + "_int" + std::to_string( intensity_level ), category, variant );
        if( res ) {
            tt = &res -> tile();
        }
    }
    // if a tile with intensity hasn't already been found then fall back to a base tile
    if( !res ) {
        res = find_tile_looks_like( id, category, variant );
        if( res ) {
            tt = &res -> tile();
        }
    }

    map &here = get_map();
    const std::string &found_id = res ? res->id() : id;

    if( !tt ) {
        // Use fog overlay as fallback for transparent terrain
        if( category == TILE_CATEGORY::TERRAIN && !here.dont_draw_lower_floor( tripoint_bub_ms( pos ) ) ) {
            draw_zlevel_overlay( tripoint_bub_ms( pos ), ll, height_3d );

            // t_open_air is plentiful at high z-levels
            // Skipping the rest of the fallback code will significantly improve performance
            if( id == "t_open_air" ) {
                return true;
            }
        }

        bool is_linear = false;
        uint32_t sym = UNKNOWN_UNICODE;
        nc_color col = c_white;
        if( category == TILE_CATEGORY::FURNITURE ) {
            const furn_str_id fid( found_id );
            if( fid.is_valid() ) {
                const furn_t &f = fid.obj();
                sym = f.symbol();
                col = f.color();
            }
        } else if( category == TILE_CATEGORY::TERRAIN ) {
            const ter_str_id tid( found_id );
            if( tid.is_valid() ) {
                const ter_t &t = tid.obj();
                sym = t.symbol();
                col = t.color();
            }
        } else if( category == TILE_CATEGORY::MONSTER ) {
            const mtype_id mid( found_id );
            if( mid.is_valid() ) {
                const mtype &mt = mid.obj();
                sym = UTF8_getch( mt.sym );
                col = mt.color;
            }
        } else if( category == TILE_CATEGORY::VEHICLE_PART ) {
            const vpart_id vpid( string_starts_with( found_id, "vp_" ) ? found_id.substr( 3 ) : found_id );
            if( vpid.is_valid() ) {
                const vpart_info &vpi = *vpid;
                if( vpi.variants.count( variant ) ) {
                    const vpart_variant &vv = vpi.variants.at( variant );
                    if( subtile == open_ ) {
                        sym = '\'';
                    } else {
                        sym = vv.get_symbol_curses( 90_degrees * rota, subtile == broken );
                    }
                    col = vpi.color;
                    subtile = -1;
                    rota = 0;
                } else if( ll != lit_level::MEMORIZED ) {
                    debugmsg( "invalid variant '%s' on vpart_id '%s'", variant, vpid.str() );
                }
            } else if( ll != lit_level::MEMORIZED ) {
                debugmsg( "invalid vpart_id '%s'", vpid.str() );
            }
        } else if( category == TILE_CATEGORY::FIELD ) {
            const field_type_id fid = field_type_id( found_id );
            sym = fid->get_intensity_level().symbol;
            col = fid->get_intensity_level().color;
        } else if( category == TILE_CATEGORY::TRAP ) {
            const trap_str_id tmp( found_id );
            if( tmp.is_valid() ) {
                const trap &t = tmp.obj();
                sym = t.sym;
                col = t.color;
            }
        } else if( category == TILE_CATEGORY::ITEM ) {
            item tmp;
            if( string_starts_with( found_id, "corpse_" ) ) {
                tmp = item( itype_corpse, calendar::turn_zero );
            } else if( item::type_is_defined( itype_id( found_id ) ) ) {
                tmp = item( itype_id( found_id ), calendar::turn_zero );
            } else {
                // Custom contextual sprite IDs are not necessarily item IDs.  A
                // missing sprite should use the generic unknown tile below without
                // asking Item_factory to construct an undefined item.
                tmp = item();
            }
            if( !tmp.is_null() ) {
                if( !variant.empty() ) {
                    tmp.set_itype_variant( variant );
                } else {
                    tmp.clear_itype_variant();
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
            size_t id_end = id.find( '$' );
            om_vision_level level = io::string_to_enum<om_vision_level>( id.substr( id_end + 1 ) );
            oter_vision_id vision_id( id.substr( 0, id_end ) );
            // if we have gotten this far, this call can't fail, because the id never would have
            // been generated to get it. Nonetheless, better safe than sorry
            if( const oter_vision::level *viewed = vision_id->viewed( level ) ) {
                sym = viewed->symbol;
                col = viewed->color;
            }
        } else if( category == TILE_CATEGORY::OVERMAP_TERRAIN ) {
            const oter_type_str_id tmp( id );
            if( tmp.is_valid() ) {
                is_linear = tmp->is_linear();
                if( !is_linear ) {
                    // if rota is for a omt with connections, it can be outside the bounds of
                    // om_direction::type. We can't do anything about that now, so just stay inbounds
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
        // Special cases for walls
        switch( sym ) {
            case LINE_XOXO:
            case LINE_XOXO_UNICODE:
                sym = LINE_XOXO_C;
                break;
            case LINE_OXOX:
            case LINE_OXOX_UNICODE:
                sym = LINE_OXOX_C;
                break;
            case LINE_XXOO:
            case LINE_XXOO_UNICODE:
                sym = LINE_XXOO_C;
                break;
            case LINE_OXXO:
            case LINE_OXXO_UNICODE:
                sym = LINE_OXXO_C;
                break;
            case LINE_OOXX:
            case LINE_OOXX_UNICODE:
                sym = LINE_OOXX_C;
                break;
            case LINE_XOOX:
            case LINE_XOOX_UNICODE:
                sym = LINE_XOOX_C;
                break;
            case LINE_XXXO:
            case LINE_XXXO_UNICODE:
                sym = LINE_XXXO_C;
                break;
            case LINE_XXOX:
            case LINE_XXOX_UNICODE:
                sym = LINE_XXOX_C;
                break;
            case LINE_XOXX:
            case LINE_XOXX_UNICODE:
                sym = LINE_XOXX_C;
                break;
            case LINE_OXXX:
            case LINE_OXXX_UNICODE:
                sym = LINE_OXXX_C;
                break;
            case LINE_XXXX:
            case LINE_XXXX_UNICODE:
                sym = LINE_XXXX_C;
                break;
            default:
                // sym goes unchanged
                break;
        }

        if( sym != 0 && sym < 256 ) {
            // see cursesport.cpp, function wattron
            const int pairNumber = col.to_color_pair_index();
            const cata_cursesport::pairs &colorpair = cata_cursesport::colorpairs[pairNumber];
            // What about isBlink?
            const bool isBold = col.is_bold();
            const int FG = colorpair.FG + ( isBold ? 8 : 0 );
            std::string generic_id = get_ascii_tile_id( sym, FG, -1 );

            // do not rotate fallback tiles for non line drawings (roads and such)
            if( !is_linear ) {
                rota = 0;
            }
            if( tileset_ptr->find_tile_type( generic_id ) ) {
                return draw_from_id_string_internal( generic_id, pos, subtile, rota,
                                                     ll, retract, nv_color_active, height_3d );
            }
            // Try again without color this time (using default color).
            generic_id = get_ascii_tile_id( sym, -1, -1 );
            if( tileset_ptr->find_tile_type( generic_id ) ) {
                return draw_from_id_string_internal( generic_id, pos, subtile, rota,
                                                     ll, retract, nv_color_active, height_3d );
            }
        }
    }

    // if id is not found, try to find a tile for the category+subcategory combination
    const std::string &category_id = TILE_CATEGORY_IDS[static_cast<size_t>( category )];
    if( !tt ) {
        if( !category_id.empty() && !subcategory.empty() ) {
            tt = tileset_ptr->find_tile_type( "unknown_" + category_id + "_" + subcategory );
        }
    }

    // if at this point we have no tile, try just the category
    if( !tt ) {
        if( !category_id.empty() ) {
            tt = tileset_ptr->find_tile_type( "unknown_" + category_id );
        }
    }

    // if we still have no tile, we're out of luck, fall back to unknown
    if( !tt ) {
        tt = tileset_ptr->find_tile_type( "unknown" );
    }

    //  this really shouldn't happen, but the tileset creator might have forgotten to define
    // an unknown tile
    if( !tt ) {
        return false;
    }

    const std::string *sprite_id = &found_id;
    point render_offset = offset;
    if( subtile != -1 && tt->multitile ) {
        bool available = false;
        if( lookup_frame_ && res ) {
            const tile_lookup_frame::subtile_result child = lookup_frame_->find_subtile( *res, category,
                    subtile );
            available = child.available;
            if( child.resolved ) {
                // A successfully resolved child skips the duplicate draw preamble.
                // Keep the legacy child id, rotation, height and zero-offset policy.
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
            // Missing children retain all original ASCII/unknown fallback behavior.
            return draw_from_id_string_internal(
                       found_id + "_" + tile_lookup_frame::subtile_keys[subtile], category, subcategory, pos, -1, rota, ll,
                       retract, nv_color_active, height_3d, 0, "", point() );
        }
    }

    const tile_type &display_tile = *tt;
    const bool has_choices = display_tile.fg.size() > 1 || display_tile.bg.size() > 1;
    const unsigned int seed = sprite_variation::capture_seed(
    { has_choices, category == TILE_CATEGORY::WEATHER }, [&]() {
        return resolve_sprite_seed( here, *sprite_id, category, pos );
    } );

    // make sure we aren't going to rotate the tile if it shouldn't be rotated.
    // BULLET is exempt: projectile sprites are intentionally rotated to point
    // along the trajectory even though the tile itself is flagged rotates:false.
    if( !display_tile.rotates && !( category == TILE_CATEGORY::NONE )
        && !( category == TILE_CATEGORY::MONSTER )
        && !( category == TILE_CATEGORY::BULLET ) ) {
        rota = 0;
    }

    unsigned int loc_rand = 0;
    if( has_choices ) {
        loc_rand = sprite_variation::mix_seed( seed );

        // idle tile animations:
        if( display_tile.animated ) {
            has_animated_tiles_ = true;
            // idle animations run during the user's turn, and the animation speed
            // needs to be defined by the tileset to look good, so we use system clock:
            std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            auto now_ms = std::chrono::time_point_cast<std::chrono::milliseconds>( now );
            std::chrono::milliseconds value = now_ms.time_since_epoch();
            // aiming roughly at the standard 60 frames per second:
            int animation_frame = value.count() / 17;
            // offset by log_rand so that everything does not blink at the same time:
            animation_frame += loc_rand;
            int frames_in_loop = display_tile.fg.get_weight();
            if( frames_in_loop == 1 ) {
                frames_in_loop = display_tile.bg.get_weight();
            }
            // loc_rand is actually the weighed index of the selected tile, and
            // for animations the "weight" is the number of frames to show the tile for:
            loc_rand = animation_frame % frames_in_loop;
        }
    }

    if( ! prevent_occlusion_retract ) {
        retract = 0;
    }

    //draw it!
    tile_render_params rp{ ll, nv_color_active, pos, m_draw_light, m_shown_anchor };
    test_draw_id = test_draw_light_log ? sprite_id : nullptr;
    // Vehicle parts carry per-instance paint tint & optional sub-tile offset/scale.
    if( category == TILE_CATEGORY::VEHICLE_PART ) {
        rp.tint = pending_part_tint_;
        render_offset += pending_part_offset_;
    }
    rp.color_grading = pending_color_grading_;
    rp.frozen_fallback = pending_frozen_fallback_;
    draw_tile_at( display_tile, screen_pos, loc_rand, rota, rp,
                  retract, height_3d, render_offset, /*allow_diagonal_rota:*/ category == TILE_CATEGORY::BULLET );

    return true;
}

// Owner-only live queries. Keep pointer-derived monster appearance and weather
// RNG consumption compatible; only the returned integer enters pure preparation.
unsigned int cata_tiles::resolve_sprite_seed( const map &here, const std::string &found_id,
        TILE_CATEGORY category, const tripoint_bub_ms &pos ) const
{
    unsigned int seed = 0;
    // TODO: determine ways other than category to differentiate more types of sprites
    switch( category ) {
        case TILE_CATEGORY::TERRAIN:
        case TILE_CATEGORY::FIELD:
        case TILE_CATEGORY::LIGHTING:
            // stationary map tiles, seed based on map coordinates
            seed = simple_point_hash( here.get_abs( pos ).raw().xy() );
            break;
        case TILE_CATEGORY::VEHICLE_PART:
            // vehicle parts, seed based on coordinates within the vehicle
            // TODO: also use some vehicle id, for less predictability
        {
            // new scope for variable declarations
            const auto vp_override = vpart_override.find( tripoint_bub_ms( pos ) );
            const bool vp_overridden = vp_override != vpart_override.end();
            if( vp_overridden ) {
                const vpart_id &vp_id = std::get<0>( vp_override->second );
                if( vp_id ) {
                    const point_rel_ms &mount = std::get<4>( vp_override->second );
                    seed = simple_point_hash( mount.raw() );
                }
            } else {
                const optional_vpart_position vp = here.veh_at( pos );
                if( vp ) {
                    seed = simple_point_hash( vp->mount_pos().raw() );
                }
            }
        }
        break;
        case TILE_CATEGORY::FURNITURE: {
            // If the furniture is not movable, we'll allow seeding by the position
            // since we won't get the behavior that occurs where the tile constantly
            // changes when the player grabs the furniture and drags it, causing the
            // seed to change.
            const furn_str_id fid( found_id );
            if( fid.is_valid() ) {
                const furn_t &f = fid.obj();
                if( !f.is_movable() ) {
                    seed = simple_point_hash( here.get_abs( pos ).raw().xy() );
                }
            }
        }
        break;
        case TILE_CATEGORY::OVERMAP_WEATHER:
        case TILE_CATEGORY::OVERMAP_TERRAIN:
        case TILE_CATEGORY::OVERMAP_VISION_LEVEL:
        case TILE_CATEGORY::MAP_EXTRA:
            seed = simple_point_hash( pos.raw().xy() );
            break;
        case TILE_CATEGORY::NONE:
            // graffiti
            if( found_id == "graffiti" ) {
                seed = std::hash<std::string> {}( here.graffiti_at( pos ) );
            } else if( string_starts_with( found_id, "graffiti" ) ) {
                seed = simple_point_hash( here.get_abs( pos ).raw().xy() );
            }
            break;
        case TILE_CATEGORY::ITEM:
        case TILE_CATEGORY::TRAP:
        case TILE_CATEGORY::BULLET:
        case TILE_CATEGORY::HIT_ENTITY:
            // TODO: come up with ways to make random sprites consistent for these types
            break;
        case TILE_CATEGORY::WEATHER:
            seed = rng_bits(); // Doesn't need to be deterministic
            break;
        case TILE_CATEGORY::MONSTER:
            // FIXME: add persistent id to Creature type, instead of using monster pointer address
            if( monster_override.find( tripoint_bub_ms( pos ) ) == monster_override.end() ) {
                seed = reinterpret_cast<uintptr_t>( get_creature_tracker().creature_at<monster>( here.get_abs(
                                                        pos ) ) );
            }
            break;
        default:
            // player
            if( string_starts_with( found_id, "player_" ) ) {
                seed = std::hash<std::string> {}( get_player_character().name );
                break;
            }
            // NPC
            if( string_starts_with( found_id, "npc_" ) ) {
                if( const npc *const guy = get_creature_tracker().creature_at<npc>( here.get_abs( pos ) ) ) {
                    seed = guy->getID().get_value();
                    break;
                }
            }
    }

    return seed;
}

bool cata_tiles::draw_sprite_at(
    const tile_type &tile, const weighted_int_list<std::vector<int>> &svlist,
    const point &p, unsigned int loc_rand, bool rota_fg, int rota,
    const tile_render_params &rp, int retract, int &height_3d, const point &offset,
    bool allow_diagonal_rota )
{
    const std::vector<int> *picked = svlist.pick( loc_rand );
    if( !picked ) {
        return true;
    }
    const std::vector<int> &spritelist = *picked;
    if( spritelist.empty() ) {
        return true;
    }

    const float opacity = rp.color_grading ? rp.color_grading->opacity : 1.0f;
    if( std::lround( 255.0f * opacity ) == 0 ) {
        height_3d += tile.height_3d;
        return true;
    }

    // blit foreground based on rotation
    bool rotate_sprite = false;
    int sprite_num = 0;
    if( !rota_fg && spritelist.size() == 1 ) {
        // Rotate single-sprite backgrounds alongside sub-tile vehicle parts so base pads align with the hull.
        rotate_sprite = !is_isometric() && pending_part_exact_angle_deg_.has_value() &&
                        rp.tint.has_value() == pending_part_tint_.has_value();
        sprite_num = 0;
    } else if( spritelist.size() == 1 ) {
        // just one tile, apply SDL sprite rotation if not in isometric mode
        rotate_sprite = true;
        sprite_num = 0;
    } else {
        // multiple rotated tiles defined: pick closest cardinal sprite and apply residual
        // continuous angle if exact_angle_deg is active for sub-tile vehicles.
        sprite_num = rota % spritelist.size();
        rotate_sprite = !is_isometric() && pending_part_exact_angle_deg_.has_value() &&
                        rp.tint.has_value() == pending_part_tint_.has_value();
    }

    const int sprite_index = spritelist[sprite_num];
    std::optional<sprite_command_frame> direct_frame;
    if( !command_frame_ ) {
        direct_frame.emplace( tileset_ptr );
    }
    sprite_command_frame &frame = command_frame_ ? *command_frame_ : *direct_frame;
    const auto ticket = frame.issue( tileset_ptr );
    if( !ticket ) {
        return false;
    }
    sprite_command_frame::submission_guard cancel_unsubmitted( frame );
    const texture *sprite_tex = tileset_ptr->get_tile( sprite_index );

    const bool recolored = rp.tint || rp.frozen_fallback ||
                           ( rp.color_grading && rp.color_grading->active() );
    if( rp.tint ) {
        if( const texture *tinted = tileset_ptr->get_tinted_tile(
                                        renderer, sprite_index, *rp.tint, sprite_tex ) ) {
            sprite_tex = tinted;
        } else if( renderer_boundary_recovery_pending() ||
                   display_buffer_scope_recovery_pending() ) {
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw_sprite_at: get_tinted_tile lost render target boundary" );
        }
    }

    const auto apply_mask = [this, sprite_index, &sprite_tex]( const color_grading_mask & mask,
    const std::string &filter = "" ) {
        if( const texture *graded = tileset_ptr->get_color_graded_tile(
                                        renderer, sprite_index, mask, sprite_tex, filter ) ) {
            sprite_tex = graded;
        } else if( renderer_boundary_recovery_pending() ||
                   display_buffer_scope_recovery_pending() ) {
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw_sprite_at: color grading lost render target boundary" );
        }
    };
    if( rp.color_grading && rp.color_grading->active() ) {
        apply_mask( *rp.color_grading );
    }
    if( rp.frozen_fallback ) {
        apply_mask( frozen_color_grading_mask() );
    }

    const cata_shader::variant_kind variant = compute_variant_kind( rp.ll,
            rp.use_night_vision_tiles );
    bool shader_bound = false;
    // Try the GPU shader variant first. On success the prepared source texture
    // drives the render and the variant transform happens per-pixel in the
    // fragment shader. On unsupported variant (untinted NORMAL, custom MEMORY
    // preset, clean session-disable) try_begin reports use_atlas; abort_frame
    // means undefined shader state -- latch recovery and throw.
    const bool use_subtile_angle = rotate_sprite && pending_part_exact_angle_deg_.has_value();
    const bool scene_lit = smooth_lighting::lit_path_for( smooth_lighting_active,
                           rp.light == draw_light::scene, lit_extent.covers( rp.pos ) ) &&
                           !allow_diagonal_rota && !use_subtile_angle;
    // sprites that keep their lit_level's look draw classic while lighting is on
    const bool shown_unlit = smooth_lighting_active && !scene_lit;
    if( test_draw_light_log && test_draw_id ) {
        test_draw_light_log->push_back( { *test_draw_id, rp.light,
                                          smooth_lighting::chosen_light_anchor( tile.light_anchor, rp.anchor ) } );
    }
    on_out_of_scope end_unlit( [shown_unlit]() {
        if( shown_unlit ) {
            if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
                vp->set_lit_suspended( false );
            }
        }
    } );
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        vp->set_lit_suspended( shown_unlit );
        const cata_shader::variant_pass::begin_result br =
            vp->try_begin( variant, m_zlev_tint_bound );
        if( br == cata_shader::variant_pass::begin_result::abort_frame ) {
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw_sprite_at: variant_pass left renderer in undefined shader-state bind" );
        }
        shader_bound = ( br == cata_shader::variant_pass::begin_result::bound );
    }

    //use night vision colors when in use
    //then use low light tile if available
    if( !shader_bound ) {
        if( recolored ) {
            std::string filter;
            if( variant == cata_shader::variant_kind::MEMORY ) {
                filter = tileset_ptr->get_memory_map_mode_at_upload();
            } else if( variant == cata_shader::variant_kind::SHADOW ) {
                filter = "color_pixel_grayscale";
            } else if( variant == cata_shader::variant_kind::NIGHT ) {
                filter = "color_pixel_nightvision";
            } else if( variant == cata_shader::variant_kind::OVEREXPOSED ) {
                filter = "color_pixel_overexposed";
            }
            if( !filter.empty() ) {
                apply_mask( color_grading_mask{}, filter );
            }
        } else if( rp.ll == lit_level::MEMORIZED ) {
            if( const texture *ptr = tileset_ptr->get_memory_tile( sprite_index ) ) {
                sprite_tex = ptr;
            }
        } else if( rp.use_night_vision_tiles ) {
            if( rp.ll != lit_level::LOW ) {
                if( const texture *ptr = tileset_ptr->get_overexposed_tile( sprite_index ) ) {
                    sprite_tex = ptr;
                }
            } else {
                if( const texture *ptr = tileset_ptr->get_night_tile( sprite_index ) ) {
                    sprite_tex = ptr;
                }
            }
        } else if( rp.ll == lit_level::LOW ) {
            if( const texture *ptr = tileset_ptr->get_shadow_tile( sprite_index ) ) {
                sprite_tex = ptr;
            }
        }
    }

    int width = 0;
    int height = 0;
    std::tie( width, height ) = sprite_tex->dimension();

    sprite_geometry_input geometry_input;
    geometry_input.screen_position = p;
    geometry_input.sprite_size = point( width, height );
    geometry_input.screen_tile_size = point( tile_width, tile_height );
    geometry_input.tileset_tile_size = point( tileset_ptr->get_tile_width(),
                                       tileset_ptr->get_tile_height() );
    geometry_input.offset = tile.offset;
    geometry_input.offset_retracted = tile.offset_retracted;
    geometry_input.extra_offset = offset;
    geometry_input.stacked_height = height_3d;
    geometry_input.retract = retract;
    geometry_input.pixelscale = tile.pixelscale;
    geometry_input.rotate_sprite = rotate_sprite;
    geometry_input.rotation = rota;
    geometry_input.isometric = is_isometric();
    geometry_input.allow_diagonal_rotation = allow_diagonal_rota;
    geometry_input.anchor_to_tile_center = !is_isometric() &&
                                           pending_part_exact_angle_deg_.has_value();
    if( !is_isometric() && pending_part_exact_angle_deg_ ) {
        if( spritelist.size() <= 1 ) {
            geometry_input.exact_angle_deg = pending_part_exact_angle_deg_;
        } else if( rotate_sprite ) {
            double snapped = 0.0;
            if( spritelist.size() == 2 ) {
                snapped = ( sprite_num % 2 ) == 1 ? 90.0 : 0.0;
            } else {
                snapped = static_cast<double>( sprite_num ) * 90.0;
            }
            double residual = std::fmod( *pending_part_exact_angle_deg_ - snapped + 540.0, 360.0 ) - 180.0;
            if( spritelist.size() == 2 && std::abs( residual ) > 90.0 ) {
                residual = residual > 0.0 ? residual - 180.0 : residual + 180.0;
            }
            geometry_input.exact_angle_deg = residual;
        }
    }
    if( tile.subtile_scale &&
        ( pending_part_scale_x_ != 1.0f || pending_part_scale_y_ != 1.0f ) && !is_isometric() ) {
        if( spritelist.size() >= 2 && ( sprite_num % 2 ) == 1 ) {
            geometry_input.scale_x = pending_part_scale_y_;
            geometry_input.scale_y = pending_part_scale_x_;
        } else {
            geometry_input.scale_x = pending_part_scale_x_;
            geometry_input.scale_y = pending_part_scale_y_;
        }
    }
    geometry_input.calculate_opaque_bounds = m_cur_bounds != nullptr;
    if( geometry_input.calculate_opaque_bounds ) {
        const SDL_Rect opaque = sprite_tex->get_opaque_rect();
        geometry_input.source_opaque_bounds = {
            point( opaque.x, opaque.y ), point( opaque.w, opaque.h )
        };
    }
    sprite_draw_command command{ *ticket, sprite_index,
                                 prepare_sprite_geometry( geometry_input ), tile.height_3d, std::nullopt };
    const sprite_geometry_result &geometry = command.geometry;
    SDL_Rect destination = { geometry.destination.origin.x, geometry.destination.origin.y,
                             geometry.destination.size.x, geometry.destination.size.y
                           };
    const double render_angle = geometry.angle;
    const CataFlipMode render_flip = static_cast<CataFlipMode>(
                                         ( geometry.flip_horizontal ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE ) |
                                         ( geometry.flip_vertical ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE ) );
    const smooth_lighting::quarter_turn render_turn = render_angle == 90.0
            ? smooth_lighting::quarter_turn::clockwise
            : render_angle == -90.0 ? smooth_lighting::quarter_turn::counterclockwise
            : smooth_lighting::quarter_turn::none;
    if( geometry.opaque_bounds ) {
        const sprite_rectangle &bounds = *geometry.opaque_bounds;
        m_cur_bounds->expand( bounds.origin.x, bounds.origin.y, bounds.size.x, bounds.size.y );
    }

    // Record this sprite for silhouette mask replay. Must happen before the
    // actual render because the render path may modify destination (d3d offset
    // workaround). Only active for ortho tiles that need tinting.
    if( m_cur_tint_sprites ) {
        const sprite_rectangle &destination = geometry.destination;
        const CataFlipMode render_flip = static_cast<CataFlipMode>(
                                             ( geometry.flip_horizontal ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE ) |
                                             ( geometry.flip_vertical ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE ) );
        m_cur_tint_sprites->push_back( { sprite_index,
            { destination.origin.x, destination.origin.y, destination.size.x, destination.size.y },
            geometry.angle, static_cast<int>( render_flip ), opacity } );
    }

    // only a bound sprite shader decodes the tint from the vertex color; with
    // no shader SDL would multiply the sprite by it
    const cata_shader::variant_pass *const lit_vp = get_shared_variant_pass();
    const bool lit_sprite = shader_bound && smooth_lighting_active && lit_vp &&
                            lit_vp->lit_takes( variant );
    // lit sprites carry the tint in the light map
    const bool apply_tint = m_cur_tint != nullptr && shader_bound && !lit_sprite &&
                            cata_shader::variant_takes_tint( variant );
    if( apply_tint ) {
        const tint_texture_mod mod = tint_texture_mod_for( *m_cur_tint );
        command.texture_mod = std::array<std::uint8_t, 4> { mod.r, mod.g, mod.b, mod.a };
    }

    if( lit_sprite ) {
        bool standing = false;
        if( !lit_per_tile ) {
            const std::optional<smooth_lighting::light_anchor> anchor =
                smooth_lighting::chosen_light_anchor( tile.light_anchor, rp.anchor );
            const SDL_Rect &opq = sprite_tex->get_opaque_rect();
            smooth_lighting::sprite_footprint footprint;
            footprint.size = point( width, height );
            footprint.opaque = half_open_rectangle<point>( point( opq.x, opq.y ),
                               point( opq.x + opq.w, opq.y + opq.h ) );
            footprint.flip_horizontal = ( render_flip & SDL_FLIP_HORIZONTAL ) != 0;
            footprint.flip_vertical = ( render_flip & SDL_FLIP_VERTICAL ) != 0;
            footprint.turn = render_turn;
            footprint.pixelscale = tile.pixelscale;
            footprint.top = ( retract > 0 ? tile.offset_retracted.y : tile.offset.y ) + offset.y -
                            ( height_3d - lit_level_height_3d );
            const smooth_lighting::tile_geometry geometry{ tileset_ptr->get_tile_width(),
                    tileset_ptr->get_tile_height(), is_isometric() };
            standing = anchor ? *anchor == smooth_lighting::light_anchor::base :
                       smooth_lighting::sprite_stands( footprint, geometry );
        }
        command.lighting = prepare_lit_sprite( *sprite_tex, destination, render_turn, render_flip,
                                               rp.pos, p, standing );
    }
    if( pending_gray_overlay_ ) {
        const SDL_Color &color = *pending_gray_overlay_;
        command.gray_overlay = std::array<std::uint8_t, 4> { color.r, color.g, color.b,
                static_cast<std::uint8_t>( std::lround( color.a * opacity ) )
                                                           };
    }
    bool d3d_adjustment = false;
#if defined(_WIN32) && defined(CROSS_LINUX)
    d3d_adjustment = direct3d_mode;
#endif
    // All world queries, asset selection and pure geometry are complete. The
    // backend sees only an owned command and this immediate owner binding.
    const sprite_asset_binding binding{ renderer, sprite_tex,
                                        command.gray_overlay ? tileset_ptr->get_silhouette_tile( sprite_index ) : nullptr,
                                        d3d_adjustment };
    if( !frame.submit( command, binding, tileset_ptr, height_3d ) ) {
        return false;
    }
    cancel_unsubmitted.accepted();
    // variant_pass unbinds on frame-end flush, as before.
    ( void )shader_bound;
    // this reference passes all the way back up the call chain back to
    // cata_tiles::draw() draw_points_cache_.tiles[z][row][col].scratch.height_3d
    // where we are accumulating the height of every sprite stacked up in a tile
    return true;
}

bool cata_tiles::draw_tile_at(
    const tile_type &tile, const point &p, unsigned int loc_rand, int rota,
    const tile_render_params &rp, int retract, int &height_3d,
    const point &offset, bool allow_diagonal_rota )
{
    int fake_int = height_3d;
    if( pending_subtile_vpart_pass_ != subtile_vpart_pass::foreground ) {
        draw_sprite_at( tile, tile.bg, p, loc_rand, /*fg:*/ false, rota, rp,
                        retract, fake_int, offset, allow_diagonal_rota );
    }
    if( pending_subtile_vpart_pass_ != subtile_vpart_pass::background ) {
        draw_sprite_at( tile, tile.fg, p, loc_rand, /*fg:*/ true, rota, rp,
                        retract, height_3d, offset, allow_diagonal_rota );
    }
    return true;
}

bool cata_tiles::would_apply_vision_effects( const visibility_type visibility ) const
{
    return visibility != visibility_type::CLEAR;
}

bool cata_tiles::apply_vision_effects( const tripoint_bub_ms &pos,
                                       const visibility_type visibility,
                                       int &height_3d )
{
    if( !would_apply_vision_effects( visibility ) ) {
        return false;
    }
    // These IDs are immutable. Reusing their storage avoids allocating and
    // freeing a long string for every covered tile on every redraw.
    static const std::array<std::string, 5> light_names = {{
            "lighting_hidden", "lighting_lowlight_light", "lighting_boomered_light",
            "lighting_boomered_dark", "lighting_lowlight_dark"
        }
    };
    const std::string *light_name = &empty_string;
    switch( visibility ) {
        case visibility_type::HIDDEN:
            light_name = &light_names[0];
            break;
        case visibility_type::LIT:
            light_name = &light_names[1];
            break;
        case visibility_type::BOOMER:
            light_name = &light_names[2];
            break;
        case visibility_type::BOOMER_DARK:
            light_name = &light_names[3];
            break;
        case visibility_type::DARK:
            light_name = &light_names[4];
            break;
        case visibility_type::CLEAR:
            // should never happen
            break;
    }

    // lighting is never rotated, though, could possibly add in random rotation?
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    m_draw_light = draw_light::fixed;
    draw_from_id_string( *light_name, TILE_CATEGORY::LIGHTING, empty_string, pos, 0, 0,
                         lit_level::LIT, false, height_3d );

    return true;
}

const memorized_tile &cata_tiles::get_terrain_memory_at( const tripoint_abs_ms &p ) const
{
    const memorized_tile &mt = get_avatar().get_memorized_tile( p );
    if( !mt.get_ter_id().empty() ) {
        return mt;
    }
    return mm_submap::default_tile;
}

const memorized_tile &cata_tiles::get_furniture_memory_at( const tripoint_abs_ms &p ) const
{
    const memorized_tile &mt = get_avatar().get_memorized_tile( p );
    if( string_starts_with( mt.get_dec_id(), "f_" ) ) {
        return mt;
    }
    return mm_submap::default_tile;
}

const memorized_tile &cata_tiles::get_trap_memory_at( const tripoint_abs_ms &p ) const
{
    const memorized_tile &mt = get_avatar().get_memorized_tile( p );
    if( string_starts_with( mt.get_dec_id(), "tr_" ) ) {
        return mt;
    }
    return mm_submap::default_tile;
}

const memorized_tile &cata_tiles::get_vpart_memory_at( const tripoint_abs_ms &p ) const
{
    const memorized_tile &mt = get_avatar().get_memorized_tile( p );
    if( string_starts_with( mt.get_dec_id(), "vp_" ) ) {
        return mt;
    }
    return mm_submap::default_tile;
}

void cata_tiles::draw_square_below( const point_bub_ms &p, const nc_color &col,
                                    const int sizefactor )
{
    flush_sprite_shader_for_untextured_draw();
    const SDL_Color sdlcol = curses_color_to_SDL( col );
    SDL_Rect sdlrect;
    const point screen = player_to_screen( p );
    if( is_isometric() ) {
        // See comments in get_window_base_tile_counts for an explanation of tile width and height
        // tw / sizefactor * 3.0 / 4.0
        sdlrect.w = ( tile_width * 3 ) / ( sizefactor * 4 );
        if( tile_width % 2 != sdlrect.w % 2 ) {
            sdlrect.w++;
        }
        // (tw / 2.0) / sizefactor * 3.0 / 4.0
        sdlrect.h = ( tile_width * 3 ) / ( sizefactor * 8 );
        if( tile_width / 2 % 2 != sdlrect.h % 2 ) {
            sdlrect.h++;
        }
        // scrx + (tw - rectw) / 2.0
        sdlrect.x = screen.x + divide_round_down( tile_width - sdlrect.w, 2 );
        // scry + th - tw / 2.0 + (tw / 2.0 - recth) / 2.0
        // Adding th and subtracting tw/2 here to cancel out the shifting in player_to_screen.
        sdlrect.y = screen.y + tile_height + divide_round_down( -tile_width - sdlrect.h * 2, 4 );
    } else {
        sdlrect.w = tile_width / sizefactor;
        if( tile_width % 2 != sdlrect.w % 2 ) {
            sdlrect.w++;
        }
        sdlrect.h = tile_height / sizefactor;
        if( tile_height % 2 != sdlrect.h % 2 ) {
            sdlrect.h++;
        }
        sdlrect.x = screen.x + divide_round_down( tile_width - sdlrect.w, 2 );
        sdlrect.y = screen.y + divide_round_down( tile_height - sdlrect.h, 2 );
    }
    geometry->rect( renderer, sdlrect, sdlcol );
}

bool cata_tiles::draw_layer_view( const tile_layer_view &view, int &height_3d )
{
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    if( view.fixed_light ) {
        m_draw_light = draw_light::fixed;
    }
    return draw_from_id_string( view.id, view.category, view.subcategory, view.position,
                                view.subtile, view.rotation, view.light, view.night_vision, height_3d );
}

bool cata_tiles::draw_terrain( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                               const std::array<bool, 5> &invisible )
{
    const tile_render_info::sprite &cached = std::get<tile_render_info::sprite>( m_cur_tile->var );
    const tile_layer_capture_input input{ p, ll, invisible, cached, nv_goggles_activated,
                                          get_map().observer_z_range( get_avatar() ) == 0 };
    return capture_terrain_layer( get_map(), get_avatar(), input, terrain_override, *layer_capture_ ) &&
           draw_layer_view( *layer_capture_, height_3d );
}

bool cata_tiles::draw_furniture( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                                 const std::array<bool, 5> &invisible )
{
    const tile_render_info::sprite &cached = std::get<tile_render_info::sprite>( m_cur_tile->var );
    const tile_layer_capture_input input{ p, ll, invisible, cached, nv_goggles_activated,
                                          get_map().observer_z_range( get_avatar() ) == 0 };
    return capture_furniture_layer( get_map(), get_avatar(), input, furniture_override,
                                    *layer_capture_ ) &&
           draw_layer_view( *layer_capture_, height_3d );
}

bool cata_tiles::draw_trap( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                            const std::array<bool, 5> &invisible )
{
    const tile_render_info::sprite &cached = std::get<tile_render_info::sprite>( m_cur_tile->var );
    const tile_layer_capture_input input{ p, ll, invisible, cached, nv_goggles_activated,
                                          get_map().observer_z_range( get_avatar() ) == 0 };
    return capture_trap_layer( get_map(), get_avatar(), input, trap_override, *layer_capture_ ) &&
           draw_layer_view( *layer_capture_, height_3d );
}

bool cata_tiles::draw_part_con( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                                const std::array<bool, 5> &invisible )
{
    // Draw the partial construction from the presence captured into the draw
    // cache during the rebuild pass (see draw_terrain). Captured only for
    // visible tiles, so the visibility gate mirrors the capture condition.
    const tile_render_info::sprite &cap =
        std::get<tile_render_info::sprite>( m_cur_tile->var );
    if( cap.part_con_content && !invisible[0] ) {
        std::string const &trname = tr_unfinished_construction.str();
        return draw_from_id_string( trname, TILE_CATEGORY::TRAP, empty_string, p, 0,
                                    0, ll, nv_goggles_activated, height_3d );
    }
    return false;
}

bool cata_tiles::draw_graffiti( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                                const std::array<bool, 5> &invisible )
{
    map &here = get_map();
    const auto override = graffiti_override.find( p );
    const bool overridden = override != graffiti_override.end();
    // Determine graffiti text and rotation: cached (from the rebuild pass, see
    // draw_terrain) for the normal visible path; live for the override path,
    // whose transient previews are not captured into the cache. An empty cached
    // text means no graffiti was present on this visible tile.
    std::string graffiti_text;
    int rotation = 0;
    lit_level lit = ll;
    if( overridden ) {
        if( !override->second ) {
            return false;
        }
        // The override only toggles presence; the displayed text still comes
        // from the live map (overrides carry no graffiti text of their own).
        graffiti_text = here.graffiti_at( p );
        rotation = here.passable( p ) ? 1 : 0;
        lit = lit_level::LIT;
    } else {
        const tile_render_info::sprite &cap =
            std::get<tile_render_info::sprite>( m_cur_tile->var );
        if( invisible[0] || cap.graffiti_content.empty() ) {
            return false;
        }
        graffiti_text = cap.graffiti_content;
        rotation = cap.graffiti_content_rotation;
    }
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    if( overridden ) {
        m_draw_light = draw_light::fixed;
    }
    const std::string tile = "graffiti_" +
                             to_upper_case( string_replace( remove_punctuations( graffiti_text ), " ",
                                            "_" ) ).substr( 0, 32 );
    return draw_from_id_string( tileset_ptr->find_tile_type( tile ) ? tile : "graffiti",
                                TILE_CATEGORY::NONE, empty_string, p, 0, rotation, lit, false, height_3d );
}

bool cata_tiles::draw_field_or_item( const tripoint_bub_ms &p, const lit_level ll, int &height_3d,
                                     const std::array<bool, 5> &invisible )
{
    const auto fld_override = field_override.find( p );
    const bool fld_overridden = fld_override != field_override.end();
    // Primary field type from the per-frame draw-points cache.
    // fd_null means no displayable field is present on this tile.
    const tile_render_info::sprite &cap =
        std::get<tile_render_info::sprite>( m_cur_tile->var );
    const field_type_id &cached_fld = cap.field_content;
    const field_type_id &fld = fld_overridden ?
                               fld_override->second : cached_fld;
    const auto it_override = item_override.find( p );
    const bool it_overridden = it_override != item_override.end();

    // Empty field/item tiles are overwhelmingly common.  The per-frame cache
    // already tells us whether an item is visible, so avoid all live map reads
    // for the common case.
    if( !fld_overridden && !cached_fld && !it_overridden &&
        ( invisible[0] || !cap.sees_items || cap.item_count == 0 ) ) {
        return false;
    }

    const auto fields = capture_field_render_views( get_map(), p, cached_fld, invisible,
                        field_override );
    std::optional<dynamic_tile_context> context;
    const auto &get_context = [&]() -> const dynamic_tile_context & {
        if( !context )
        {
            context.emplace( capture_dynamic_tile_context( get_map(), p ) );
        }
        return *context;
    };
    std::optional<std::vector<item_layer_view>> layer_items;

    bool ret_draw_field = false;
    bool ret_draw_items = false;

    auto draw_layer_field = [&]( const std::string & terfurn_key,
    const lit_level & ll, const field_render_view & view ) {
        auto itt = tileset_ptr->field_layer_data.find( terfurn_key );
        if( itt != tileset_ptr->field_layer_data.end() ) {
            const bool nv = nv_goggles_activated;
            const int subtile = view.context_subtile;
            const int rotation = view.context_rotation;

            // go through all the layer variants
            for( const layer_context_sprites &layer_var : itt->second ) {
                if( fld.id().str() == layer_var.id ) {

                    // get the sprite to draw
                    // roll is based on the maptile seed to keep visuals consistent
                    int roll = simple_point_hash( p.xy().raw() ) % layer_var.total_weight;
                    std::string sprite_to_draw;
                    for( const auto &sprite_list : layer_var.sprite ) {
                        roll = roll - sprite_list.second;
                        if( roll < 0 ) {
                            sprite_to_draw = sprite_list.first;
                            break;
                        }
                    }

                    // if we have found info on the item go through and draw its stuff
                    ret_draw_field = draw_from_id_string( sprite_to_draw, TILE_CATEGORY::FIELD, empty_string, p,
                                                          subtile, rotation, ll, nv, height_3d, view.intensity, "", layer_var.offset );
                    break;
                }
            }
            return true;
        }
        return false;
    };

    auto draw_layer_item = [&]( const std::string & terfurn_key, bool & drawtop ) {
        // go through all the layer variants
        auto itt = tileset_ptr->item_layer_data.find( terfurn_key );
        if( itt != tileset_ptr->item_layer_data.end() ) {
            if( !layer_items ) {
                layer_items.emplace( capture_item_layer_views( get_map(), p ) );
            }
            for( const layer_context_sprites &layer_var : itt->second ) {
                for( const item_layer_view &i : *layer_items ) {
                    if( i.id == layer_var.id ) {
                        // if an item matches draw it and break
                        const std::string layer_it_category = i.category;
                        const lit_level layer_lit = ll;
                        const bool layer_nv = nv_goggles_activated;

                        // get the sprite to draw
                        // roll is based on the item seed to keep visuals consistent
                        int roll = i.seed % layer_var.total_weight;
                        std::string sprite_to_draw;
                        for( const auto &sprite_list : layer_var.sprite ) {
                            roll = roll - sprite_list.second;
                            if( roll < 0 ) {
                                sprite_to_draw = sprite_list.first;
                                break;
                            }
                        }

                        std::string layer_variant = i.variant;
                        if( !layer_var.append_suffix.empty() ) {
                            layer_variant += layer_var.append_suffix;
                        }

                        // Contextual sprite IDs name tiles, not item definitions.  If a
                        // tileset's layering data references a missing sprite, leave the
                        // uppermost item for the normal item draw path below instead of
                        // trying to construct an item from the sprite ID.
                        if( !find_tile_looks_like( sprite_to_draw, TILE_CATEGORY::ITEM,
                                                   layer_variant ) ) {
                            continue;
                        }
                        restore_on_out_of_scope restore_mask( pending_color_grading_ );
                        pending_color_grading_ = i.color_grading;
                        // if we have found info on the item go through and draw its stuff
                        draw_from_id_string( sprite_to_draw, TILE_CATEGORY::ITEM, layer_it_category, p, 0,
                                             0, layer_lit, layer_nv, height_3d, 0, layer_variant,
                                             layer_var.offset );

                        // if the top item is already being layered don't draw it later
                        if( i.same_type_as_uppermost ) {
                            drawtop = false;
                        }

                        break;
                    }
                }
            }
            return true;
        }
        return false;
    };

    for( const field_render_view &view : fields ) {
        if( fld_overridden ) {
            ret_draw_field = draw_from_id_string( view.id, TILE_CATEGORY::FIELD, empty_string,
                                                  p, view.subtile, view.rotation, lit_level::LIT,
                                                  false, height_3d, view.intensity );
            continue;
        }
        const dynamic_tile_context &tile = get_context();
        bool has_drawn_field = draw_layer_field( tile.furniture, ll, view );
        if( !has_drawn_field ) {
            has_drawn_field = draw_layer_field( tile.terrain, ll, view );
        }
        if( !has_drawn_field ) {
            draw_from_id_string( view.id, TILE_CATEGORY::FIELD, empty_string,
                                 p, view.subtile, view.rotation, ll, nv_goggles_activated,
                                 height_3d, view.intensity );
        }
    }

    if( fld.obj().display_items ) {
        itype_id it_id;
        mtype_id mon_id;
        std::string variant;
        bool hilite = false;
        bool drawtop = true;
        const itype *it_type;

        if( !invisible[0] ) {
            const dynamic_tile_context &tile = get_context();
            bool has_drawn_item = draw_layer_item( tile.furniture, drawtop );
            // start by drawing the layering data if available
            // attempt furniture ids, then flags, then terrain ids, then flags
            if( !has_drawn_item ) {
                for( const std::string &f : tile.furniture_flags ) {
                    has_drawn_item |= draw_layer_item( f, drawtop );
                }
                if( !has_drawn_item ) {
                    has_drawn_item = draw_layer_item( tile.terrain, drawtop );
                    if( !has_drawn_item ) {
                        for( const std::string &f : tile.terrain_flags ) {
                            draw_layer_item( f, drawtop );
                        }
                    }
                }
            }
        }

        variant.clear();
        if( drawtop || it_overridden ) {
            if( it_overridden ) {
                it_id = std::get<0>( it_override->second );
                mon_id = std::get<1>( it_override->second );
                hilite = std::get<2>( it_override->second );
                it_type = item::find_type( it_id );
            } else if( !invisible[0] && cap.sees_items ) {
                it_id = cap.item_content;
                mon_id = cap.item_corpse_mtype;
                if( !cap.item_variant.empty() ) {
                    variant = cap.item_variant;
                }
                hilite = cap.item_count > 1;
                it_type = item::find_type( it_id );
            } else {
                it_type = nullptr;
            }
            if( it_type && !it_id.is_null() ) {

                const std::string disp_id = it_id == itype_corpse && mon_id ?
                                            "corpse_" + mon_id.str() : it_id.str();
                const std::string it_category = it_type->get_item_type_string();
                const lit_level lit = it_overridden ? lit_level::LIT : ll;
                const bool nv = it_overridden ? false : nv_goggles_activated;
                restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
                if( it_overridden ) {
                    m_draw_light = draw_light::fixed;
                }

                restore_on_out_of_scope restore_mask( pending_color_grading_ );
                pending_color_grading_ = it_overridden ? it_type->color_grading : cap.item_color_grading;
                ret_draw_items = draw_from_id_string( disp_id, TILE_CATEGORY::ITEM, it_category, p, 0,
                                                      0, lit, nv, height_3d, 0, variant );
                if( ret_draw_items && hilite ) {
                    draw_item_highlight( p, height_3d );
                }
            }
        }
        // we may still need to draw the highlight
        else if( cap.item_count > 1 && cap.sees_items ) {
            draw_item_highlight( p, height_3d );
        }
    }
    return ret_draw_field && ret_draw_items;
}

bool cata_tiles::draw_vpart_no_roof( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                     const std::array<bool, 5> &invisible )
{
    return draw_vpart( p, ll, height_3d, invisible, false );
}

bool cata_tiles::draw_vpart_roof( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                  const std::array<bool, 5> &invisible )
{
    return draw_vpart( p, ll, height_3d, invisible, true );
}

std::optional<std::pair<std::string, std::string>> cata_tiles::resolve_subtile_vpart_tile(
            const tile_render_info::sprite::subtile_vpart_entry &entry ) const
{
    if( !tileset_ptr || !entry.id.is_valid() ) {
        return std::nullopt;
    }
    const vpart_info &info = entry.id.obj();
    if( info.has_flag( VPFLAG_SHELL ) &&
        !has_direct_vpart_tile( *tileset_ptr, "vp_subtile_" + entry.id.str(), entry.variant ) &&
        !has_direct_vpart_tile( *tileset_ptr, "vp_" + entry.id.str(), entry.variant ) ) {
        return std::nullopt;
    }
    const std::string subtile_tile_id = "vp_subtile_" + entry.id.str();
    const std::string standard_tile_id = "vp_" + entry.id.str();
    std::string tile_id = has_direct_vpart_tile( *tileset_ptr, subtile_tile_id, entry.variant ) ?
                          subtile_tile_id : standard_tile_id;
    std::string variant = entry.variant;
    if( info.has_flag( "ENGINE_HOOD" ) ) {
        std::set<vpart_id> seen;
        for( vpart_id id = entry.id; id.is_valid() && seen.insert( id ).second;
             id = vpart_id( id->looks_like ) ) {
            if( has_direct_vpart_tile( *tileset_ptr, "vp_subtile_" + id.str(), entry.variant ) ) {
                tile_id = "vp_subtile_" + id.str();
                break;
            }
            if( has_direct_vpart_tile( *tileset_ptr, "vp_" + id.str(), entry.variant ) ) {
                tile_id = "vp_" + id.str();
                break;
            }
        }
    }
    if( info.has_flag( "ENGINE_HOOD" ) && ( entry.subtile == open_ || entry.subtile == broken ) ) {
        const std::string state = entry.subtile == open_ ? "open" : "broken";
        std::optional<std::string> resolved;
        std::set<vpart_id> seen;
        for( vpart_id id = entry.id; id.is_valid() && seen.insert( id ).second;
             id = vpart_id( id->looks_like ) ) {
            resolved = find_direct_vpart_subtile( *tileset_ptr, "vp_subtile_" + id.str(),
                                                  entry.variant, state );
            if( !resolved ) {
                resolved = find_direct_vpart_subtile( *tileset_ptr, "vp_" + id.str(),
                                                      entry.variant, state );
            }
            if( resolved ) {
                break;
            }
        }
        if( resolved ) {
            tile_id = *resolved;
            variant.clear();
        } else if( entry.subtile == open_ ) {
            return std::nullopt;
        }
    }
    return std::make_pair( std::move( tile_id ), std::move( variant ) );
}

int cata_tiles::subtile_vpart_z_order(
    const tile_render_info::sprite::subtile_vpart_entry &entry ) const
{
    int z_order = entry.z_order * 10;
    if( !entry.id.is_valid() ) {
        return z_order;
    }
    const vpart_info &info = entry.id.obj();
    if( info.has_flag( VPFLAG_LIGHT ) ) {
        z_order = std::max( z_order, vpart_location_center->z_order * 10 ) + 4;
    } else if( info.has_flag( "ENGINE_HOOD" ) ) {
        ++z_order;
    } else if( info.has_flag( VPFLAG_OPENABLE ) && info.has_flag( VPFLAG_OBSTACLE ) ) {
        z_order += 2;
    } else if( info.has_flag( "HALF_BOARD" ) || info.has_flag( "FULL_BOARD" ) ||
               info.has_flag( VPFLAG_WINDOW ) ) {
        z_order += 3;
    }
    const auto tile = resolve_subtile_vpart_tile( entry );
    if( !tile ) {
        return z_order;
    }
    std::optional<tile_lookup_res> resolved = find_tile_looks_like(
                tile->first, TILE_CATEGORY::VEHICLE_PART, tile->second );
    if( !resolved ) {
        return z_order;
    }
    if( entry.subtile >= 0 &&
        entry.subtile < static_cast<int>( tile_lookup_frame::subtile_keys.size() ) &&
        resolved->tile().multitile ) {
        const std::string &state = tile_lookup_frame::subtile_keys[entry.subtile];
        const std::vector<std::string> &states = resolved->tile().available_subtiles;
        if( std::find( states.begin(), states.end(), state ) != states.end() ) {
            const std::optional<tile_lookup_res> child = find_tile_looks_like(
                        resolved->id() + "_" + state, TILE_CATEGORY::VEHICLE_PART, "" );
            if( child ) {
                resolved = child;
            }
        }
    }
    return resolved->tile().vehicle_z_order.value_or( z_order );
}

bool cata_tiles::draw_subtile_vpart_entry(
    const tile_render_info::sprite::subtile_vpart_entry &entry,
    const tripoint_bub_ms &p, const lit_level ll, int &height_3d, const subtile_vpart_pass pass )
{
    const auto tile = resolve_subtile_vpart_tile( entry );
    if( !tile ) {
        return false;
    }
    const int tw = tileset_ptr->get_tile_width();
    const int th = tileset_ptr->get_tile_height();
    int local_height = height_3d;
    restore_on_out_of_scope restore_tint( pending_part_tint_ );
    restore_on_out_of_scope restore_angle( pending_part_exact_angle_deg_ );
    restore_on_out_of_scope restore_off( pending_part_offset_ );
    restore_on_out_of_scope restore_sx( pending_part_scale_x_ );
    restore_on_out_of_scope restore_sy( pending_part_scale_y_ );
    restore_on_out_of_scope restore_pass( pending_subtile_vpart_pass_ );
    pending_subtile_vpart_pass_ = pass;
    pending_part_tint_ = entry.tint;
    pending_part_exact_angle_deg_ = entry.exact_angle_deg;
    pending_part_offset_ = point( static_cast<int>( std::lround( entry.offset_x * tw ) ),
                                  static_cast<int>( std::lround( entry.offset_y * th ) ) );
    pending_part_scale_x_ = entry.scale_x;
    pending_part_scale_y_ = entry.scale_y;
    const bool ret = draw_from_id_string(
                         tile->first,
                         TILE_CATEGORY::VEHICLE_PART, empty_string, p,
                         entry.subtile, entry.rotation, ll,
                         nv_goggles_activated, local_height, 0,
                         tile->second );
    if( ret && pass != subtile_vpart_pass::background ) {
        pending_subtile_vpart_pass_ = subtile_vpart_pass::all;
        pending_part_exact_angle_deg_.reset();
        pending_part_scale_x_ = 1.0f;
        pending_part_scale_y_ = 1.0f;
        if( entry.has_cargo && ll != lit_level::MEMORIZED ) {
            draw_item_highlight( p, local_height );
        }
        if( !entry.carried_furn.empty() ) {
            draw_from_id_string( entry.carried_furn,
                                 TILE_CATEGORY::FURNITURE, empty_string, p, 0,
                                 angle_to_dir4( 0_degrees ), ll,
                                 nv_goggles_activated, local_height );
        }
        height_3d = std::max( height_3d, local_height );
    }
    return ret;
}

bool cata_tiles::draw_vpart( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                             const std::array<bool, 5> &invisible, bool roof )
{
    const tile_render_info::sprite &cap =
        std::get<tile_render_info::sprite>( m_cur_tile->var );

    if( cap.vpart_content.is_null() ) {
        return false;
    }
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    if( vpart_override.find( p ) != vpart_override.end() ) {
        m_draw_light = draw_light::fixed;
    }

    if( invisible[0] ) {
        ll = lit_level::MEMORIZED;
    }
    if( !cap.subtile_vparts.empty() ) {
        if( m_deferring_subtile_pass ) {
            if( !roof ) {
                m_deferred_subtile_tiles.push_back( { m_cur_tile, ll, height_3d, invisible } );
            }
            return false;
        }
        int max_height = height_3d;
        bool drew_any = false;
        std::vector<std::pair<int, const tile_render_info::sprite::subtile_vpart_entry *>> entries;
        for( const tile_render_info::sprite::subtile_vpart_entry &entry : cap.subtile_vparts ) {
            if( entry.is_roof == roof ) {
                entries.emplace_back( subtile_vpart_z_order( entry ), &entry );
            }
        }
        std::stable_sort( entries.begin(), entries.end(), []( const auto & a, const auto & b ) {
            return a.first < b.first || ( a.first == b.first && a.second->sort_y < b.second->sort_y );
        } );
        for( size_t first = 0; first < entries.size(); ) {
            size_t last = first + 1;
            while( last < entries.size() && entries[last].first == entries[first].first ) {
                ++last;
            }
            for( const subtile_vpart_pass pass : {
                     subtile_vpart_pass::background, subtile_vpart_pass::foreground
                 } ) {
                for( size_t i = first; i < last; ++i ) {
                    int local_height = height_3d;
                    if( draw_subtile_vpart_entry( *entries[i].second, p, ll, local_height, pass ) ) {
                        drew_any = true;
                        max_height = std::max( max_height, local_height );
                    }
                }
            }
            first = last;
        }
        if( !roof ) {
            height_3d = max_height;
        }
        return drew_any;
    }
    if( !invisible[0] ) {
        // Normal or override path — both read from the per-frame cache
        int height_3d_temp = height_3d;
        pending_part_tint_ = cap.vpart_tint;
        const bool ret = draw_from_id_string(
                             "vp_" + cap.vpart_content.str(),
                             TILE_CATEGORY::VEHICLE_PART, empty_string, p,
                             cap.vpart_subtile, cap.vpart_rotation, ll,
                             nv_goggles_activated, height_3d_temp, 0,
                             cap.vpart_variant );
        pending_part_tint_ = std::nullopt;
        if( ret && cap.vpart_has_cargo ) {
            draw_item_highlight( p, height_3d_temp );
        }
        if( !roof ) {
            height_3d = height_3d_temp;
        }
        if( ret && !cap.vpart_carried_furn.empty() ) {
            draw_from_id_string( cap.vpart_carried_furn,
                                 TILE_CATEGORY::FURNITURE, empty_string, p, 0,
                                 angle_to_dir4( 0_degrees ), ll,
                                 nv_goggles_activated, height_3d );
        }
        return ret;
    } else if( !roof ) {
        // Memory path: invisible, no-roof only.
        // Use a local copy of height_3d so the memory tile does not
        // affect z-ordering of tiles drawn after it.
        int height_3d_mem = height_3d;
        return draw_from_id_string(
                   cap.vpart_content.str(),
                   TILE_CATEGORY::VEHICLE_PART, empty_string, p,
                   cap.vpart_subtile, cap.vpart_rotation,
                   lit_level::MEMORIZED, nv_goggles_activated,
                   height_3d_mem, 0, cap.vpart_variant );
    }
    return false;
}

std::optional<point_rel_ms> cata_tiles::vehicle_preview_click_delta(
    const catacurses::window &w_disp, const vehicle &veh, const point &coord_px )
{
    if( is_isometric() ) {
        return std::nullopt;
    }
    const window_dimensions dim = get_window_dimensions( w_disp );
    const point win_px_beg = dim.window_pos_pixel;
    const point win_px_size = dim.window_size_pixel / get_scaling_factor();
    const half_open_rectangle<point> bounds( win_px_beg, win_px_beg + win_px_size );
    if( !bounds.contains( coord_px ) ) {
        return std::nullopt;
    }
    const int saved_zoom = g->get_zoom();
    on_out_of_scope restore_scale( [this, saved_zoom]() {
        set_draw_scale( saved_zoom );
    } );
    set_draw_scale( veh.is_subtile() ? 24 : 16 );
    const point step_px = veh.is_subtile()
                          ? point( std::max( 1, tile_width / 4 ), std::max( 1, tile_height / 4 ) )
                          : point( std::max( 1, tile_width ), std::max( 1, tile_height ) );
    const point win_center = win_px_beg + win_px_size / 2;
    const point diff = coord_px - win_center;
    return point_rel_ms(
               divide_round_down( diff.x + step_px.x / 2, step_px.x ),
               divide_round_down( diff.y + step_px.y / 2, step_px.y ) );
}

SDL_Rect cata_tiles::vehicle_preview_selection_rect( const point_rel_ms &first,
        const point_rel_ms &second, const point_rel_ms &cursor_vp_mount,
        const point &center_px, const point &tile_size )
{
    const point_rel_ms first_tile = ( first + cursor_vp_mount ).rotate( 3 );
    const point_rel_ms second_tile = ( second + cursor_vp_mount ).rotate( 3 );
    const int left = std::min( first_tile.x(), second_tile.x() );
    const int top = std::min( first_tile.y(), second_tile.y() );
    const int right = std::max( first_tile.x(), second_tile.x() );
    const int bottom = std::max( first_tile.y(), second_tile.y() );
    return SDL_Rect{ center_px.x + left * tile_size.x, center_px.y + top * tile_size.y,
                     ( right - left + 1 ) *tile_size.x, ( bottom - top + 1 ) *tile_size.y };
}

bool cata_tiles::draw_vehicle_preview( const catacurses::window &w_disp, const vehicle &veh,
                                       const point_rel_ms &cursor_vp_mount, int &cpart,
                                       const std::optional<std::pair<point_rel_ms, point_rel_ms>> &selection, int deck )
{
    // Reuses the normal map sprite path (draw_from_id_string, exactly as draw_vpart does) to
    // render the vehicle into an arbitrary curses window, without modifying the core renderer.
    // The trick: temporarily repoint the draw origin (o/op) and scale at the target window, draw
    // each part at a synthetic tile coordinate relative to the cursor, then restore on exit.

    // Isometric tilesets use a different projection that this simple rectangular grid does
    // not handle; signal the caller to fall back to the ASCII display.
    if( is_isometric() ) {
        return false;
    }

    // This temporarily rescales the shared tile context. cata_tiles::draw() does not reset
    // the scale every frame, so we must restore it before returning or the map would stay
    // at the preview scale.
    restore_on_out_of_scope restore_origin( o );
    restore_on_out_of_scope restore_pixel_origin( op );
    restore_on_out_of_scope restore_entity_offset( m_entity_draw_offset );
    const int saved_zoom = g->get_zoom();
    on_out_of_scope restore_scale( [this, saved_zoom]() {
        set_draw_scale( saved_zoom );
    } );
    // Fixed preview scale (16 == native tile size). Lower it to fit more of large vehicles.
    constexpr int preview_scale = 16;
    set_draw_scale( preview_scale );

    // Target window rectangle, in screen pixels.
    const window_dimensions dim = get_window_dimensions( w_disp );
    const point win_px_beg = dim.window_pos_pixel;
    // This panel is drawn into the logical display buffer. Generic window
    // dimensions include UI scaling in their size, but not their position.
    const point win_px_size = dim.window_size_pixel / get_scaling_factor();
    point center_px = win_px_beg + ( win_px_size - point( tile_width, tile_height ) ) / 2;

    // Repurpose the draw origin so a synthetic tile coordinate maps straight to a screen
    // pixel: player_to_screen( pos ) == op + ( pos - o ) * { tile_width, tile_height } in the
    // non-isometric case. With o == (0,0) and op == window centre, synthetic tile (0,0)
    // lands at the centre, where the cursor part is drawn.
    o = point::zero;
    op = center_px;
    m_entity_draw_offset = point::zero;

    // Clip to the panel so an oversized vehicle does not bleed into neighbouring windows.
    const bool had_clip = RenderIsClipEnabled( renderer );
    SDL_Rect saved_clip;
    RenderGetClipRect( renderer, &saved_clip );
    on_out_of_scope restore_clip( [this, had_clip, saved_clip]() {
        RenderSetClipRect( renderer, had_clip ? &saved_clip : nullptr );
    } );
    const SDL_Rect clip{ win_px_beg.x, win_px_beg.y, win_px_size.x, win_px_size.y };
    RenderSetClipRect( renderer, &clip );

    int center_part = -1;
    if( veh.is_subtile() ) {
        // Scale preview up slightly so 0.125m parts are clear in the workshop pane
        const int subtile_preview_scale = 24;
        set_draw_scale( subtile_preview_scale );
        const int tw = tileset_ptr->get_tile_width();
        const int th = tileset_ptr->get_tile_height();
        center_px = win_px_beg + ( win_px_size - point( tile_width, tile_height ) ) / 2;
        op = center_px;
        constexpr int subtile_step = 4; // 1 mount step = 1/8 tile = tw / 4 px at zoomed preview
        for( int part_idx = 0; part_idx < veh.part_count(); ++part_idx ) {
            const vehicle_part &vp = veh.part( part_idx );
            if( vp.removed || vp.is_fake || vp.hidden || vp.mount_level != deck ) {
                continue;
            }
            const vpart_info &vpi = vp.info();
            const point_rel_ms q_sub = ( vp.mount + cursor_vp_mount ).rotate( 3 );
            const point cell( divide_round_down( q_sub.x(), subtile_step ),
                              divide_round_down( q_sub.y(), subtile_step ) );
            const tripoint_bub_ms screen_tile( tripoint( cell, 0 ) );
            const point remainder = q_sub.raw() - cell * subtile_step;
            restore_on_out_of_scope restore_tint( pending_part_tint_ );
            restore_on_out_of_scope restore_off( pending_part_offset_ );
            restore_on_out_of_scope restore_sx( pending_part_scale_x_ );
            restore_on_out_of_scope restore_sy( pending_part_scale_y_ );
            pending_part_offset_ = point( remainder.x * tw / subtile_step, remainder.y * th / subtile_step );
            const point eff_sz = vpi.has_flag( "SELECTABLE_ORIENTATION" ) ? vpi.sub_size :
                                 veh.effective_sub_size( vp );
            pending_part_scale_x_ = std::clamp( static_cast<float>( eff_sz.y ) / 4.0f, 0.25f, 2.5f );
            pending_part_scale_y_ = std::clamp( static_cast<float>( eff_sz.x ) / 4.0f, 0.25f, 2.5f );
            if( get_option<bool>( "VEHICLE_PART_COLOR" ) ) {
                pending_part_tint_ = vp.has_custom_color() ? vp.get_color( true ).fg
                                     : vpi.default_tint_color;
            }
            const int subtile = ( vp.open && vpi.has_flag( VPFLAG_OPENABLE ) ) ? open_
                                : ( vp.is_broken() ? broken : 0 );
            int height_3d = 0;
            draw_from_id_string( "vp_" + vpi.id.str(), TILE_CATEGORY::VEHICLE_PART, empty_string,
                                 screen_tile, subtile, vpi.has_flag( "SELECTABLE_ORIENTATION" ) ?
                                 angle_to_dir4( vp.direction ) : 0, lit_level::LIT, false, height_3d, 0,
                                 vp.variant );
            if( vpi.has_flag( VPFLAG_CARGO ) && !veh.get_items( vp ).empty() ) {
                draw_item_highlight( screen_tile, height_3d );
            }
            if( q_sub == point_rel_ms::zero ) {
                center_part = part_idx;
            }
        }
    } else {
        // One sprite per structural square, mirroring the ASCII display_veh().
        for( const int part_idx : veh.all_parts_at_location( vpart_location_structure ) ) {
            const vehicle_part &vp = veh.part( part_idx );
            if( vp.mount_level != deck ) {
                continue;
            }
            const vpart_display vd = veh.get_display_of_tile( vp.mount_pos3(), false, false );
            if( vd.id.is_null() ) {
                continue;
            }
            // Same fixed, heading-independent layout transform the ASCII view uses.
            const point_rel_ms q = ( vp.mount + cursor_vp_mount ).rotate( 3 );
            const tripoint_bub_ms screen_tile( tripoint( q.x(), q.y(), 0 ) );
            const int subtile = vd.is_open ? open_ : vd.is_broken ? broken : 0;
            // Canonical (un-rotated) orientation, the tile analogue of the ASCII path's
            // rotate=false symbols. If the whole vehicle looks rotated by a multiple of 90
            // degrees, change this to 1, 2 or 3.
            const int rotation = 0;
            int height_3d = 0;
            // Tint with the DISPLAYED part's paint (which may be a board/door on top
            // of this structure frame), mirroring the main-map path. The frame itself
            // is never colored by a palette, so checking vp here would always be empty.
            pending_part_tint_ = get_vpart_tint( veh, vp.mount_pos3() );
            draw_from_id_string( "vp_" + vd.id.str(), TILE_CATEGORY::VEHICLE_PART, empty_string,
                                 screen_tile, subtile, rotation, lit_level::LIT, false, height_3d, 0,
                                 vd.variant.id );
            pending_part_tint_ = std::nullopt;
            if( vd.has_cargo ) {
                // Cargo space holding items: overlay the item-highlight, as the map path does.
                draw_item_highlight( screen_tile, height_3d );
            }
            if( q == point_rel_ms::zero ) {
                center_part = part_idx;   // the part under the cursor, drawn at the window centre
            }
        }
    }
    cpart = center_part;

    if( selection ) {
        const point sel_cell = veh.is_subtile()
                               ? point( std::max( 1, tile_width / 4 ), std::max( 1, tile_height / 4 ) )
                               : point( tile_width, tile_height );
        const point sel_origin = veh.is_subtile()
                                 ? center_px + point( tile_width / 2, tile_height / 2 ) - sel_cell / 2
                                 : center_px;
        const SDL_Rect area = vehicle_preview_selection_rect( selection->first, selection->second,
                              cursor_vp_mount, sel_origin, sel_cell );
        SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
        GetRenderDrawBlendMode( renderer, saved_blend );
        SDL_Color saved_color{ 0, 0, 0, 255 };
        SDL_GetRenderDrawColor( renderer.get(), &saved_color.r, &saved_color.g, &saved_color.b,
                                &saved_color.a );
        on_out_of_scope restore_overlay_state( [this, saved_blend, saved_color]() {
            SetRenderDrawBlendMode( renderer, saved_blend );
            SetRenderDrawColor( renderer, saved_color.r, saved_color.g, saved_color.b, saved_color.a );
        } );
        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
        flush_sprite_shader_for_untextured_draw();
        // Include empty cells while keeping the vehicle sprites visible below the selection.
        geometry->rect( renderer, area, SDL_Color{ 64, 160, 255, 72 } );
        SetRenderDrawColor( renderer, 96, 192, 255, 255 );
        RenderDrawRect( renderer, &area );
    }

    if( veh.is_subtile() ) {
        const int cell_w = std::max( 4, tile_width / 4 );
        const int cell_h = std::max( 4, tile_height / 4 );
        const point ctr = center_px + point( tile_width / 2, tile_height / 2 );
        const SDL_Rect cell_rect{ ctr.x - cell_w / 2, ctr.y - cell_h / 2, cell_w, cell_h };
        SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
        GetRenderDrawBlendMode( renderer, saved_blend );
        SDL_Color saved_color{ 0, 0, 0, 255 };
        SDL_GetRenderDrawColor( renderer.get(), &saved_color.r, &saved_color.g, &saved_color.b,
                                &saved_color.a );
        on_out_of_scope restore_cursor_state( [this, saved_blend, saved_color]() {
            SetRenderDrawBlendMode( renderer, saved_blend );
            SetRenderDrawColor( renderer, saved_color.r, saved_color.g, saved_color.b, saved_color.a );
        } );
        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
        flush_sprite_shader_for_untextured_draw();
        if( cpart >= 0 && cpart < veh.part_count() ) {
            const point esz = veh.effective_sub_size( veh.part( cpart ) );
            const int fp_w = std::max( cell_w, esz.y * cell_w );
            const int fp_h = std::max( cell_h, esz.x * cell_h );
            const SDL_Rect fp_rect{ ctr.x - fp_w / 2, ctr.y - fp_h / 2, fp_w, fp_h };
            SetRenderDrawColor( renderer, 80, 210, 255, 210 );
            RenderDrawRect( renderer, &fp_rect );
        }
        geometry->rect( renderer, cell_rect, SDL_Color{ 255, 225, 40, 72 } );
        SetRenderDrawColor( renderer, 255, 235, 60, 255 );
        RenderDrawRect( renderer, &cell_rect );
    } else {
        // Mark the selected cell with the "cursor" sprite (the yellow selection box, the same
        // sprite the look-around cursor uses). The cursor part is at the synthetic origin, i.e.
        // the window centre. Drawn after the parts so it sits on top, and still inside the clip.
        draw_from_id_string( "cursor", tripoint_bub_ms( tripoint::zero ), 0, 0, lit_level::LIT,
                             false );
    }

    return true;
}

SDL_Texture *cata_tiles::render_character_preview( const Character &ch, const int scale,
        int &out_w, int &out_h )
{
    // The paper-doll preview reuses the normal map sprite path (draw_entity_with_overlays,
    // the same routine that paints the player on the map) but redirects the draw origin and
    // render target at an offscreen texture, the same trick draw_vehicle_preview uses for the
    // vehicle construction UI. Isometric tilesets use a projection this flat layout does not
    // handle, so bail and let the caller show nothing.
    out_w = 0;
    out_h = 0;
    if( is_isometric() || scale <= 0 ) {
        return nullptr;
    }

    // draw() resets o/op every map frame, so they need no manual restore, but set_draw_scale
    // persists across frames; capture and restore it like draw_vehicle_preview does.
    const int saved_zoom = g->get_zoom();
    set_draw_scale( scale );

    // Use the opaque sprite bounds cached when the tileset was loaded. Reading
    // pixels back from the GPU here stalls every appearance change on mobile.
    const int work_w = tile_width * 3;
    const int work_h = tile_height * 3;
    if( work_w <= 0 || work_h <= 0 ) {
        set_draw_scale( saved_zoom );
        return nullptr;
    }

    if( !char_preview_work_tex || char_preview_work_w != work_w || char_preview_work_h != work_h ) {
        char_preview_work_tex = CreateTexture( renderer, SDL_PIXELFORMAT_ARGB8888,
                                               SDL_TEXTUREACCESS_TARGET, work_w, work_h );
        if( !char_preview_work_tex ) {
            set_draw_scale( saved_zoom );
            return nullptr;
        }
        SetTextureBlendMode( char_preview_work_tex, SDL_BLENDMODE_BLEND );
        char_preview_work_w = work_w;
        char_preview_work_h = work_h;
    }

    // Place the base tile centred horizontally and one tile up from the bottom, leaving a full
    // tile of margin on every side so even large overlays land inside the work canvas.
    op = point( tile_width, work_h - tile_height * 2 );
    o = point::zero;
    m_entity_draw_offset = point::zero;

    sprite_screen_bounds bounds;
    sprite_screen_bounds *const previous_bounds = m_cur_bounds;
    m_cur_bounds = &bounds;
    on_out_of_scope restore_bounds( [&]() {
        m_cur_bounds = previous_bounds;
    } );
    bool drawn = false;
    {
        scoped_render_target preview_scope( renderer, char_preview_work_tex.get()
                                            , get_shared_variant_pass()
                                          );
        if( preview_scope.is_valid() ) {
            const SDL_Rect clip{ 0, 0, work_w, work_h };
            RenderSetClipRect( renderer, &clip );
            SetRenderDrawColor( renderer, 0, 0, 0, 0 );
            RenderClear( renderer );

            int height_3d = 0;
            // Force a stable right-facing pose regardless of the avatar's current facing.
            draw_entity_with_overlays( ch, tripoint_bub_ms( tripoint::zero ), lit_level::BRIGHT,
                                       height_3d, FacingDirection::RIGHT );

            drawn = bounds.valid;
            RenderSetClipRect( renderer, nullptr );
        }
    }

    if( !drawn ) {
        set_draw_scale( saved_zoom );
        return nullptr;
    }

    const point min( std::max( 0, bounds.x ), std::max( 0, bounds.y ) );
    const point max( std::min( work_w, bounds.x + bounds.w ) - 1,
                     std::min( work_h, bounds.y + bounds.h ) - 1 );

    if( max.x < min.x || max.y < min.y ) {
        // Nothing was drawn (e.g. a tileset with no player sprite); show nothing.
        set_draw_scale( saved_zoom );
        return nullptr;
    }

    const int crop_w = max.x - min.x + 1;
    const int crop_h = max.y - min.y + 1;

    // (Re)allocate the cropped result target at the exact bounding-box size, so ImGui::Image
    // samples it with default 0..1 UVs and no padding shows around the sprite.
    if( !char_preview_tex || char_preview_w != crop_w || char_preview_h != crop_h ) {
        char_preview_tex = CreateTexture( renderer, SDL_PIXELFORMAT_ARGB8888,
                                          SDL_TEXTUREACCESS_TARGET, crop_w, crop_h );
        if( !char_preview_tex ) {
            set_draw_scale( saved_zoom );
            return nullptr;
        }
        SetTextureBlendMode( char_preview_tex, SDL_BLENDMODE_BLEND );
        char_preview_w = crop_w;
        char_preview_h = crop_h;
    }

    SDL_Texture *result = nullptr;
    {
        scoped_render_target crop_scope( renderer, char_preview_tex.get()
                                         , get_shared_variant_pass()
                                       );
        if( crop_scope.is_valid() ) {
            SetRenderDrawColor( renderer, 0, 0, 0, 0 );
            RenderClear( renderer );
            const SDL_Rect src{ min.x, min.y, crop_w, crop_h };
            const SDL_Rect dst{ 0, 0, crop_w, crop_h };
            RenderCopy( renderer, char_preview_work_tex, &src, &dst );
            result = char_preview_tex.get();
            out_w = crop_w;
            out_h = crop_h;
        }
    }

    set_draw_scale( saved_zoom );
    return result;
}

std::optional<creature_render_view> cata_tiles::capture_critter_view(
    const tripoint_bub_ms &p, bool invisible ) const
{
    const auto override = monster_override.find( p );
    if( override != monster_override.end() ) {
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
    return capture_creature_render_view( get_map(), get_player_character(),
                                         get_creature_tracker().creature_at( p, true ), p, invisible );
}

bool cata_tiles::draw_critter_at( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                  const std::array<bool, 5> &invisible )
{
    const map &here = get_map();

    // Fast path: with no creature on this tile (and no debug monster override
    // active), there is nothing to draw here — skip the creature_at hash lookup.
    if( monster_override.empty() && m_creature_positions.find( p ) == m_creature_positions.end() ) {
        return false;
    }

    // Apply creature animation offsets (move glide, got-hit reaction, attack lunge)
    // to this sprite. Guarded so terrain and everything drawn afterward keep a zero
    // offset. All kinds defer to the post-z-level overlay pass so the offset sprite
    // sits on top of terrain instead of being overdrawn by rows painted later.
    restore_on_out_of_scope restore_entity_offset( m_entity_draw_offset );
    point off;
    bool near_subtile = false;
    bool inside_subtile = false;
    float subtile_sort_y = static_cast<float>( p.y() );
    if( monster_override.empty() ) {
        if( const optional_vpart_position ovp = here.veh_at( p ) ) {
            const vehicle &veh = ovp->vehicle();
            if( veh.is_subtile() ) {
                near_subtile = true;
                const Creature *crit = get_creature_tracker().creature_at( p );
                const Character *ch = crit ? crit->as_character() : nullptr;
                const int p_idx = ch ? veh.find_passenger_part( *ch ) : -1;
                if( p_idx >= 0 ) {
                    inside_subtile = true;
                    const vehicle_part &pvp = veh.part( p_idx );
                    const double dx = pvp.world_offset[0].x - pvp.precalc[0].x();
                    const double dy = pvp.world_offset[0].y - pvp.precalc[0].y();
                    subtile_sort_y = static_cast<float>( p.y() + dy );
                    if( is_isometric() ) {
                        off.x += static_cast<int>( std::lround( ( dx - dy ) * tile_width * 0.5 ) );
                        off.y += static_cast<int>( std::lround( ( dx + dy ) * tile_width * 0.25 ) );
                    } else {
                        off.x += static_cast<int>( std::lround( dx * tile_width ) );
                        off.y += static_cast<int>( std::lround( dy * tile_height ) );
                    }
                }
            }
        }
        if( m_deferring_subtile_pass && !near_subtile ) {
            for( const tripoint_bub_ms &nb : here.points_in_radius( p, 1 ) ) {
                if( nb == p ) {
                    continue;
                }
                const optional_vpart_position nvp = here.veh_at( nb );
                if( nvp && nvp->vehicle().is_subtile() ) {
                    near_subtile = true;
                    break;
                }
            }
        }
    }
    if( m_deferring_subtile_pass && near_subtile ) {
        m_deferred_subtile_critters.push_back( { p, ll, height_3d, invisible, subtile_sort_y, inside_subtile } );
        return false;
    }
    if( !m_creature_anims.empty() || !m_creature_hit_anims.empty() ||
        !m_creature_attack_anims.empty() ) {
        const tripoint_abs_ms abs = here.get_abs( p );
        const auto move_it = m_creature_anims.find( abs );
        const auto hit_it = m_creature_hit_anims.find( abs );
        const auto atk_it = m_creature_attack_anims.find( abs );
        const bool has_move = move_it != m_creature_anims.end();
        const bool has_hit = hit_it != m_creature_hit_anims.end();
        const bool has_atk = atk_it != m_creature_attack_anims.end();
        if( has_move || has_hit || has_atk ) {
            // Keep the idle redraw heartbeat alive while any animation is active.
            has_animated_tiles_ = true;
            // Pixel vector for moving one tile in direction d, in this view's basis
            // (handles isometric and zoom exactly).
            const point screen_here = player_to_screen( p.xy() );
            const auto tile_dir_to_px = [&]( const point & d ) -> point {
                const point screen_there = player_to_screen( p.xy() + point_rel_ms( d.x, d.y ) );
                return screen_there - screen_here;
            };
            if( has_move ) {
                const creature_move_anim &anim = move_it->second;
                // Remaining fraction of the trip back to the old tile.
                const float t = move_anim_eased( anim.curve, anim.progress );
                const float back = 1.0f - t;
                const point raw_delta = tile_dir_to_px( anim.delta_tiles );
                off.x += static_cast<int>( raw_delta.x * back );
                off.y += static_cast<int>( raw_delta.y * back );
                // Half-tile vertical hop (curve-dependent shape; zero for smooth).
                const float h = move_anim_hop( anim.curve, anim.progress );
                if( h != 0.0f ) {
                    off.y -= static_cast<int>( h * ( tile_height * 0.5f ) );
                }
            }
            if( has_hit ) {
                const creature_hit_anim &anim = hit_it->second;
                if( anim.dir_tiles.x != 0 || anim.dir_tiles.y != 0 ) {
                    // Horizontal knockback: pushed away from the attacker and back.
                    const float k = lunge_out_and_back( anim.progress ) * anim.magnitude_tiles;
                    const point dir_px = tile_dir_to_px( anim.dir_tiles );
                    off.x += static_cast<int>( dir_px.x * k );
                    off.y += static_cast<int>( dir_px.y * k );
                } else {
                    // Vertical pop-and-fall, on top of any glide motion.
                    const float b = hit_anim_bounce( anim.progress );
                    off.y -= static_cast<int>( b * ( tile_height * anim.magnitude_tiles ) );
                }
            }
            if( has_atk ) {
                // Lunge toward the struck target and back.
                const creature_attack_anim &anim = atk_it->second;
                const float l = lunge_out_and_back( anim.progress ) * anim.dist_tiles;
                const point dir_px = tile_dir_to_px( anim.dir_tiles );
                off.x += static_cast<int>( dir_px.x * l );
                off.y += static_cast<int>( dir_px.y * l );
            }
        }
    }
    if( off != point::zero ) {
        if( m_collecting_glide_critters && off.y > 0 ) {
            m_deferred_glide_critters.push_back( { p, ll, height_3d, invisible } );
            return false;
        }
        m_entity_draw_offset = off;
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
        const std::optional<tile_lookup_res> resolved = find_tile_looks_like( id, TILE_CATEGORY::MONSTER,
                view.variant );
        frozen_fallback = view.variant == "frozen" &&
                          ( !resolved || resolved->id().find( "_var_frozen" ) == std::string::npos );
        pending_frozen_fallback_ = frozen_fallback;
        result = draw_from_id_string( id, TILE_CATEGORY::MONSTER, view.species, p, corner,
                                      view.rotation, view.overridden ? lit_level::LIT : ll, false, height_3d,
                                      0, view.variant );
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
    if( invisible[0] ) {
        return false;
    }

    // No creature anywhere in this (x,y) column — nothing can cast a shadow down
    // onto this tile, so skip the upward creature_at scan entirely. This is the
    // common case (creatures are sparse); only columns that actually contain a
    // creature pay for the scan.
    if( m_creature_columns.find( p.xy() ) == m_creature_columns.end() ) {
        return false;
    }

    tripoint_bub_ms scan_p( p + tripoint::above );
    map &here = get_map();
    Character &you = get_player_character();
    const Creature *pcritter = nullptr;
    // Search for a creature above
    while( pcritter == nullptr && scan_p.z() <= here.max_z() &&
           !here.dont_draw_lower_floor( scan_p ) &&
           scan_p.z() - here.observer_position( you ).z() <= here.observer_z_range( you ) ) {
        pcritter = get_creature_tracker().creature_at( scan_p, true );
        scan_p.z()++;
    }

    // Abort if no creature found
    if( pcritter == nullptr ) {
        return false;
    }
    const Creature &critter = *pcritter;

    // Shadow and attitude icons are UI overlays, not body sprites.
    // exclude from tint tracking and shader tint
    sprite_screen_bounds *saved_bounds = m_cur_bounds;
    auto *saved_tint = m_cur_tint_sprites;
    const tile_tint *saved_tile_tint = m_cur_tint;
    m_cur_bounds = nullptr;
    m_cur_tint_sprites = nullptr;
    m_cur_tint = nullptr;
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    m_draw_light = draw_light::fixed;

    // Draw shadow
    if( draw_from_id_string( "shadow", TILE_CATEGORY::NONE, empty_string, p,
                             0, 0, ll, false, height_3d ) && scan_p.z() - 1 > here.observer_position( you ).z() &&
        you.sees( here, critter ) ) {

        const std::string disposition = capture_creature_disposition( here, you, critter );
        if( !disposition.empty() && tileset_ptr->find_tile_type( disposition ) ) {
            draw_from_id_string( disposition, TILE_CATEGORY::NONE, empty_string, p, 0, 0,
                                 lit_level::LIT, false, height_3d );
        }
        m_cur_bounds = saved_bounds;
        m_cur_tint_sprites = saved_tint;
        m_cur_tint = saved_tile_tint;
        return true;
    } else {
        m_cur_bounds = saved_bounds;
        m_cur_tint_sprites = saved_tint;
        m_cur_tint = saved_tile_tint;
        return false;
    }
}

bool cata_tiles::draw_zone_mark( const tripoint_bub_ms &p, lit_level ll, int &height_3d,
                                 const std::array<bool, 5> &invisible )
{
    if( invisible[0] ) {
        return false;
    }

    if( !g->is_zones_manager_open() ) {
        return false;
    }

    const zone_manager &mgr = zone_manager::get_manager();
    const tripoint_abs_ms abs = get_map().get_abs( p );
    const zone_data *zone = mgr.get_bottom_zone( abs );

    if( zone && zone->has_options() ) {
        const mark_option *option = dynamic_cast<const mark_option *>( &zone->get_options() );

        if( option && !option->get_mark().empty() ) {
            restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
            m_draw_light = draw_light::fixed;
            return draw_from_id_string( option->get_mark(), TILE_CATEGORY::NONE, empty_string, p,
                                        0, 0, ll, nv_goggles_activated, height_3d );
        }
    }

    return false;
}

bool cata_tiles::draw_zombie_revival_indicators( const tripoint_bub_ms &pos, const lit_level /*ll*/,
        int &height_3d, const std::array<bool, 5> &invisible )
{
    if( invisible[0] || item_override.find( pos ) != item_override.end() ) {
        return false;
    }

    const tile_render_info::sprite &cap =
        std::get<tile_render_info::sprite>( m_cur_tile->var );
    if( !cap.sees_items || cap.item_count == 0 ) {
        return false;
    }

    map &here = get_map();
    restore_on_out_of_scope<draw_light> restore_light( m_draw_light );
    if( true ) {
        m_draw_light = draw_light::fixed;
    }
    for( item &i : here.i_at( pos ) ) {
        if( i.can_revive() ) {
            return draw_from_id_string( ZOMBIE_REVIVAL_INDICATOR, TILE_CATEGORY::NONE,
                                        empty_string, pos, 0, 0, lit_level::LIT, false, height_3d );
        }
    }
    return false;
}

// SDL3 gpu renderer applies the bound custom fragment shader to every draw
// command, textured or not, so untextured geometry must not run under a sprite
// shader. next sprite's try_begin rebinds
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
    // Draws zlevel fog using geometry renderer
    // Slower than sprites so only use as fallback when sprite missing
    const point screen = player_to_screen( p.xy() );
    SDL_Rect draw_rect;
    if( is_isometric() ) {
        // See comments in get_window_base_tile_counts for an explanation of tile width
        // and height.
        //
        // Because different tilesets may have different tile shapes, we cannot
        // draw a tile that fits every tileset, so this only acts as a placeholder
        // and the tilesets should make a tile that matches the shape of other
        // sprites.
        draw_rect.x = screen.x;
        // scry
        // + th - tw / 2.0   /* cancel out the shifting in player_to_screen */
        // - height_3d
        // + tw / 8.0        /* shift 1/4 of normal height to avoid overlap among overlays */
        draw_rect.y = screen.y + tile_height - tile_width * 3 / 8 - height_3d;
        draw_rect.w = tile_width;
        // Make the tile half the normal height to avoid overlap among overlays
        draw_rect.h = tile_width / 4;
    } else {
        draw_rect.x = screen.x;
        draw_rect.y = screen.y - height_3d;
        draw_rect.w = tile_width;
        draw_rect.h = tile_height;
    }

    // Overlay color is based on light level
    SDL_Color fog_color = curses_color_to_SDL( c_black );
    if( ll == lit_level::BRIGHT_ONLY || ll == lit_level::BRIGHT || ll == lit_level::LIT ) {
        fog_color = curses_color_to_SDL( c_light_gray );
    } else if( ll == lit_level::LOW ) {
        fog_color = curses_color_to_SDL( c_dark_gray );
    }
    // Setting for fog transparency
    // On isometric tilesets, fog intensity scales with zlevel_height in tile_config.json
    fog_color.a = fog_alpha;

    // Change blend mode for transparency to work
    // Disable after to avoid visual bugs
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    geometry->rect( renderer, draw_rect, fog_color );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
}

void cata_tiles::draw_entity_view( const entity_render_view &view, const tripoint_bub_ms &p,
                                   lit_level ll, int &height_3d )
{
    const int base_height = height_3d;
    restore_on_out_of_scope restore_mask( pending_color_grading_ );
    restore_on_out_of_scope restore_frozen( pending_frozen_fallback_ );
    const bool frozen_fallback = pending_frozen_fallback_;
    pending_color_grading_ = view.color_grading;
    if( !view.body.empty() ) {
        const auto category = to_TILE_CATEGORY.find( view.category );
        if( category == to_TILE_CATEGORY.end() ) {
            debugmsg( "invalid tile category %s", view.category );
        }
        if( view.rotation >= -1 ) {
            draw_from_id_string( view.body, category == to_TILE_CATEGORY.end() ? TILE_CATEGORY::NONE :
                                 category->second, empty_string, p, corner, view.rotation, ll, false, height_3d );
        }
    }
    for( size_t i = 0; i < view.overlays.size(); ++i ) {
        const auto &overlay = view.overlays[i];
        const bool icon = is_creature_overlay_icon( overlay.first );
        pending_color_grading_ = icon ? std::nullopt :
                                 i < view.overlay_masks.size() && view.overlay_masks[i] ?
                                 view.overlay_masks[i] : view.color_grading;
        pending_frozen_fallback_ = !icon && frozen_fallback;
        std::string id = overlay.first;
        if( find_overlay_looks_like( view.male, overlay.first, overlay.second, id ) ) {
            int overlay_height = view.stack_overlays ? height_3d : base_height;
            if( view.rotation >= -1 ) {
                draw_from_id_string( id, TILE_CATEGORY::NONE, empty_string, p, corner,
                                     view.rotation, ll, false, overlay_height );
            }
            height_3d = std::max( height_3d, overlay_height );
        }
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

std::shared_ptr<tileset> tileset_cache::find_fresh_cached( const tileset_cache_key &key,
        const uint64_t current_renderer_instance_gen, const uint64_t current_gpu_textures_gen ) const
{
    // Note: superseded entry is still skipped even if replacement expired
    for( auto it = live_.rbegin(); it != live_.rend(); ++it ) {
        if( it->superseded || !( it->key == key ) ) {
            continue;
        }
        std::shared_ptr<tileset> cached = it->bundle.lock();
        if( !cached ) {
            continue;
        }
        if( cached->get_renderer_instance_generation_at_upload() == current_renderer_instance_gen
            && cached->get_gpu_textures_generation_at_upload() == current_gpu_textures_gen ) {
            return cached;
        }
        return nullptr;
    }
    return nullptr;
}

void tileset_cache::track_bundle( const tileset_cache_key &key,
                                  const std::shared_ptr<tileset> &bundle )
{
    prune_expired();
    for( live_entry &entry : live_ ) {
        if( entry.key == key ) {
            entry.superseded = true;
        }
    }
    live_.push_back( live_entry{ key, bundle, false } );
}

void tileset_cache::prune_expired()
{
    live_.erase( std::remove_if( live_.begin(), live_.end(), []( const live_entry & e ) {
        return e.bundle.expired();
    } ), live_.end() );
}

std::shared_ptr<const tileset> tileset_cache::load_tileset( const std::string &tileset_id,
        const SDL_Renderer_Ptr &renderer, const bool precheck, const bool force, const bool pump_events,
        const bool terrain, const std::string &memory_map_mode,
        const uint64_t current_renderer_instance_gen, const uint64_t current_gpu_textures_gen,
        const atlas_upload_poll &poll, atlas_replay_quarantine *const quarantine,
        atlas_upload_interrupt *const out_interrupt )
{
    if( out_interrupt ) {
        *out_interrupt = atlas_upload_interrupt::none;
    }
    const tileset_cache_key key {
        tileset_id, memory_map_mode, compute_tileset_filter_fingerprint( memory_map_mode )
    };

    // Reuse a bundle uploaded against the current generations unless a reload
    // is forced. A metadata-only precheck bundle (empty id) is rebuilt when a
    // real load arrives.
    if( !force ) {
        if( std::shared_ptr<tileset> fresh = find_fresh_cached( key, current_renderer_instance_gen,
                                             current_gpu_textures_gen ) ) {
            if( precheck || !fresh->get_tileset_id().empty() ) {
                return fresh;
            }
        }
    }

    // Build the candidate in isolation and publish only on a fully successful
    // upload, so an interrupted load never replaces the live bundle in the
    // cache or in any consumer.
    std::shared_ptr<tileset> candidate = std::make_shared<tileset>();
    loader loader( *candidate, renderer, memory_map_mode, key.filter_fingerprint );
    const atlas_upload_interrupt interrupt =
        loader.load( tileset_id, precheck, pump_events, terrain,
                     current_renderer_instance_gen, current_gpu_textures_gen, poll, quarantine );
    if( interrupt != atlas_upload_interrupt::none ) {
        if( out_interrupt ) {
            *out_interrupt = interrupt;
        }
        // Candidate dropped; its textures are already in the quarantine. The
        // cache entry and every live tileset_ptr stay on the previous bundle.
        return nullptr;
    }
    // load() recorded the generations on the bundle during upload.
    track_bundle( key, candidate );
    return candidate;
}

void tileset_cache::release_live_atlases()
{
    prune_expired();
    for( const live_entry &entry : live_ ) {
        if( std::shared_ptr<tileset> ts = entry.bundle.lock() ) {
            ts->release_gpu_atlases();
        }
    }
}

atlas_upload_interrupt tileset_cache::replay_live_atlases( const SDL_Renderer_Ptr &renderer,
        const uint64_t renderer_instance_gen, const uint64_t gpu_textures_gen,
        const atlas_upload_poll &poll, atlas_replay_quarantine &quarantine )
{
    // upload with applied config, not the one each bundle last saw, so recovery
    // never restores stale memory atlas or scale filter
    const tile_atlas_config &applied = applied_tile_atlas_config();
    prune_expired();
    for( live_entry &entry : live_ ) {
        if( poll ) {
            const atlas_upload_interrupt interrupt = poll();
            if( interrupt != atlas_upload_interrupt::none ) {
                return interrupt;
            }
        }
        std::shared_ptr<tileset> ts = entry.bundle.lock();
        if( !ts ) {
            continue;
        }
        const std::optional<atlas_bake_plan> plan = resolve_atlas_bake_plan( applied.mode );
        if( !plan ) {
            // probe lost the renderer boundary, so this entry keeps its old key
            return atlas_upload_interrupt::shader_boundary_lost;
        }
        const atlas_upload_interrupt interrupt =
            loader::upload_atlases( *ts, renderer, applied.mode, applied.fingerprint,
                                    *plan, ts->get_atlas_descriptors(),
                                    renderer_instance_gen, gpu_textures_gen, false, poll,
                                    &quarantine );
        if( interrupt != atlas_upload_interrupt::none ) {
            // this entry keeps its old key and stays tracked for retry
            return interrupt;
        }
        // two entries may now share a key; neither becomes superseded
        entry.key.memory_preset = applied.mode;
        entry.key.filter_fingerprint = applied.fingerprint;
    }
    return atlas_upload_interrupt::none;
}

bool tileset_cache::any_live_bundle_needs_repair( const std::string &applied_mode,
        const uint64_t applied_fingerprint, const bool shader_variants_available ) const
{
    for( const live_entry &entry : live_ ) {
        const std::shared_ptr<tileset> ts = entry.bundle.lock();
        if( classify_bundle( ts.get() ) != bundle_state::uploaded ) {
            continue;
        }
        if( bundle_needs_repair( ts->get_bake_plan_at_upload(),
                                 ts->get_memory_map_mode_at_upload(),
                                 ts->get_filter_fingerprint_at_upload(), applied_mode,
                                 applied_fingerprint, shader_variants_available ) ) {
            return true;
        }
    }
    return false;
}


/* Animation Functions */
/* -- Inits */
void cata_tiles::init_explosion( const tripoint_bub_ms &p, int radius )
{
    do_draw_explosion = true;
    exp_pos = p;
    exp_rad = radius;
}
void cata_tiles::init_custom_explosion_layer( const std::map<tripoint_bub_ms, explosion_tile>
        &layer )
{
    do_draw_custom_explosion = true;
    custom_explosion_layer = layer;
}
effect_handle cata_tiles::init_explosion_light( const std::map<tripoint_bub_ms, float> &intensity,
        const explosion_light_str_id &effect,
        const tripoint_bub_ms &center, float radius_tiles,
        float per_ms, float end_progress,
        bool circular_shockwave,
        shockwave_state::sw_shape shock_shape,
        const tripoint_bub_ms &shock_target,
        float shock_half_angle )
{
    // Append a new asynchronous blast; existing ones keep playing (concurrent
    // overlap). It advances itself each frame via advance_explosion_lights().
    active_explosion_light a;
    a.radial = intensity;
    a.effect = effect;
    a.center = center;
    a.radius_tiles = radius_tiles;
    a.progress = 0.0f;
    a.per_ms = per_ms;
    a.end_progress = end_progress;
    a.circular_shockwave = circular_shockwave;
    a.shock_shape = shock_shape;
    a.shock_target = shock_target;
    a.shock_half_angle = shock_half_angle;
    m_explosion_lights.push_back( std::move( a ) );
    const effect_handle h = alloc_handle( effect_kind::explosion_light );
    m_explosion_lights.back().handle = h;
    return h;
}
// Elapsed steady-clock ms since the last tick stored in \p last_ms, capped so a
// long stall (pause, heavy turn) advances at most one frame's worth instead of
// jumping the whole effect. Updates \p last_ms and returns 0 on the priming call
// (when last_ms was empty) or when no positive time has passed. Shared by the
// wall-clock present effects (explosion lights, screen shake).
int64_t cata_tiles::capped_frame_dt_ms( std::optional<int64_t> &last_ms )
{
    const int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now().time_since_epoch() ).count();
    if( !last_ms ) {
        last_ms = now_ms;
        return 0;
    }
    const int64_t dt_raw = now_ms - *last_ms;
    last_ms = now_ms;
    if( dt_raw <= 0 ) {
        return 0;
    }
    constexpr int64_t max_step_ms = 1000 / 15;
    return std::min( dt_raw, max_step_ms );
}
void cata_tiles::advance_explosion_lights()
{
    if( m_explosion_lights.empty() ) {
        m_explosion_light_last_ms.reset();
        // No blasts: make sure no stale distortion rings linger. The shockwave
        // list is only rebuilt by draw_explosion_light_frame(), which stops being
        // called once the list is empty, so clear it here instead.
        clear_shockwaves();
        return;
    }
    const int64_t dt = capped_frame_dt_ms( m_explosion_light_last_ms );
    if( dt <= 0 ) {
        return;
    }
    for( auto it = m_explosion_lights.begin(); it != m_explosion_lights.end(); ) {
        it->progress += it->per_ms * static_cast<float>( dt );
        bool erase_this = it->progress >= it->end_progress;
        // A centred blast leaves the bubble together with its centre.
        if( !erase_this && !get_map().inbounds( it->center ) ) {
            erase_this = true;
        }
        if( erase_this ) {
            m_handle_index.erase( it->handle );
            it = m_explosion_lights.erase( it );
        } else {
            ++it;
        }
    }
    // If the last blast just finished, drop its distortion ring now rather than
    // waiting for a frame draw that will no longer happen.
    if( m_explosion_lights.empty() ) {
        clear_shockwaves();
    }
}
void cata_tiles::advance_screen_shake_frame()
{
    if( !screen_shake_active() ) {
        m_screen_shake_last_ms.reset();
        return;
    }
    const int64_t dt = capped_frame_dt_ms( m_screen_shake_last_ms );
    if( dt <= 0 ) {
        return;
    }
    advance_screen_shake( dt );
}
effect_handle cata_tiles::init_bullet_anim( const std::vector<tripoint_bub_ms> &points,
        const std::vector<std::string> &sprites,
        const std::vector<int> &rotations,
        bool as_line, float per_ms )
{
    if( points.empty() ) {
        return 0;
    }
    active_bullet_anim anim;
    anim.points = points;
    anim.sprites = sprites;
    anim.rotations = rotations;
    anim.as_line = as_line;
    anim.per_ms = per_ms;
    constexpr float burst_gap_ms = 55.0f;
    constexpr float max_stagger_ms = 275.0f;
    const auto pending = std::count_if( m_bullet_anims.begin(), m_bullet_anims.end(),
    []( const active_bullet_anim & a ) {
        return a.head == 0.0f && a.life == 0.0f;
    } );
    anim.start_delay_ms = std::min( max_stagger_ms,
                                    burst_gap_ms * static_cast<float>( pending ) );
    m_bullet_anims.push_back( std::move( anim ) );
    const effect_handle h = alloc_handle( effect_kind::bullet );

    m_bullet_anims.back().handle = h;
    return h;
}
void cata_tiles::advance_bullet_anims()
{
    if( m_bullet_anims.empty() ) {
        m_bullet_anim_last_ms.reset();
        return;
    }
    const int64_t dt = capped_frame_dt_ms( m_bullet_anim_last_ms );
    if( dt <= 0 ) {
        return;
    }
    for( auto it = m_bullet_anims.begin(); it != m_bullet_anims.end(); ) {
        // Hold this shot frozen and invisible until its stagger delay elapses, then
        // spend only the leftover dt (the overshoot past zero) on its first step so
        // the rhythm stays even regardless of where the delay lands within a frame.
        float step_ms = static_cast<float>( dt );
        if( it->start_delay_ms > 0.0f ) {
            it->start_delay_ms -= step_ms;
            if( it->start_delay_ms > 0.0f ) {
                ++it;
                continue;
            }
            // Crossed zero this frame: the negative remainder is the leftover time.
            step_ms = -it->start_delay_ms;
            it->start_delay_ms = 0.0f;
        }
        if( it->as_line ) {
            // The whole gun-line shows at once; per_ms counts its short life to 1.
            it->life += it->per_ms * step_ms;
            if( it->life >= 1.0f ) {
                m_handle_index.erase( it->handle );
                it = m_bullet_anims.erase( it );
                continue;
            }
        } else {
            // The dot sweeps one point per per_ms step; done past the last point.
            it->head += it->per_ms * step_ms;
            if( it->head >= static_cast<float>( it->points.size() ) ) {
                m_handle_index.erase( it->handle );
                it = m_bullet_anims.erase( it );
                continue;
            }
        }
        // Drop the tracer if all its path tiles have left the reality bubble.
        if( !it->points.empty() && !any_tile_in_bubble( it->points ) ) {
            m_handle_index.erase( it->handle );
            it = m_bullet_anims.erase( it );
            continue;
        }
        ++it;
    }
}
void cata_tiles::init_draw_bullet( const tripoint_bub_ms &p, std::string name, int rotation )
{
    do_draw_bullet = true;
    bul_pos.push_back( p );
    bul_id.push_back( std::move( name ) );
    bul_rotation.push_back( rotation );
}
void cata_tiles::init_draw_bullets( const std::vector<tripoint_bub_ms> &ps,
                                    const std::vector<std::string> &names, const std::vector<int> &rotations )
{
    do_draw_bullet = true;
    bul_pos.insert( bul_pos.end(), ps.begin(), ps.end() );
    bul_id.insert( bul_id.end(), names.begin(), names.end() );
    bul_rotation.insert( bul_rotation.end(), rotations.begin(), rotations.end() );
}
void cata_tiles::init_draw_hit( const Creature &critter, float damage_fraction,
                                const point &dir_tiles, bool dead )
{
    hit_animation hit;
    hit.timestamp = std::chrono::steady_clock::now();
    hit.creature_ptr = g->shared_from( critter );
    do_draw_hit = true;
    hit_animations.push_front( hit );
    // Optional "got hit" reaction, sharing the move-animation machinery. Skip it
    // for a creature that just died: it gets a death animation instead, and a
    // lingering bounce keyed to this now-empty tile would be wrongly replayed if
    // another creature (e.g. the player) steps onto the tile within its lifetime.
    if( !dead ) {
        start_creature_hit_anim( critter.pos_abs(), damage_fraction, dir_tiles,
                                 critter.is_avatar() );
    }
}

void cata_tiles::init_draw_line( const tripoint_bub_ms &p, std::vector<tripoint_bub_ms> trajectory,
                                 std::string name, bool target_line )
{
    do_draw_line = true;
    is_target_line = target_line;
    line_pos = p;
    line_endpoint_id = std::move( name );
    line_trajectory = std::move( trajectory );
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
void cata_tiles::init_draw_weather( weather_printable weather, std::string name )
{
    do_draw_weather = true;
    weather_name = std::move( name );
    anim_weather = std::move( weather );
}
void cata_tiles::init_draw_sct()
{
    do_draw_sct = true;
}
void cata_tiles::init_draw_zones( const tripoint_bub_ms &_start, const tripoint_bub_ms &_end,
                                  const tripoint_rel_ms &_offset )
{
    do_draw_zones = true;
    zone_start = _start;
    zone_end = _end;
    zone_offset = _offset;
}
void cata_tiles::init_draw_async_anim( const tripoint_bub_ms &p, const std::string &tile_id )
{
    do_draw_async_anim = true;
    async_anim_layer[ p ] = tile_id;
}
void cata_tiles::init_draw_radiation_override( const tripoint_bub_ms &p, const int rad )
{
    radiation_override.emplace( p, rad );
}
void cata_tiles::init_draw_terrain_override( const tripoint_bub_ms &p, const ter_id &id )
{
    terrain_override.emplace( p, id );
}
void cata_tiles::init_draw_furniture_override( const tripoint_bub_ms &p, const furn_id &id )
{
    furniture_override.emplace( p, id );
}
void cata_tiles::init_draw_graffiti_override( const tripoint_bub_ms &p, const bool has )
{
    graffiti_override.emplace( p, has );
}
void cata_tiles::init_draw_trap_override( const tripoint_bub_ms &p, const trap_id &id )
{
    trap_override.emplace( p, id );
}
void cata_tiles::init_draw_field_override( const tripoint_bub_ms &p, const field_type_id &id )
{
    field_override.emplace( p, id );
}
void cata_tiles::init_draw_item_override( const tripoint_bub_ms &p, const itype_id &id,
        const mtype_id &mid, const bool hilite )
{
    item_override.emplace( p, std::make_tuple( id, mid, hilite ) );
}
void cata_tiles::init_draw_vpart_override( const tripoint_bub_ms &p, const vpart_id &id,
        const int part_mod, const units::angle &veh_dir, const bool hilite, const point_rel_ms &mount )
{
    vpart_override.emplace( p, std::make_tuple( id, part_mod, veh_dir, hilite, mount ) );
}
void cata_tiles::init_draw_monster_override( const tripoint_bub_ms &p, const mtype_id &id,
        const int count,
        const bool more, const Creature::Attitude att )
{
    monster_override.emplace( p, std::make_tuple( id, count, more, att ) );
}

/* -- Void Animators */
void cata_tiles::void_explosion()
{
    do_draw_explosion = false;
    exp_pos = {-1, -1, -1};
    exp_rad = -1;
}
void cata_tiles::void_custom_explosion()
{
    do_draw_custom_explosion = false;
    custom_explosion_layer.clear();
}
void cata_tiles::void_explosion_light()
{
    for( const active_explosion_light &a : m_explosion_lights ) {
        m_handle_index.erase( a.handle );
    }
    m_explosion_lights.clear();
    m_explosion_light_last_ms.reset();
    clear_shockwaves();
}
void cata_tiles::void_bullet()
{
    do_draw_bullet = false;
    bul_pos.clear();
    bul_id.clear();
    bul_rotation.clear();
}
void cata_tiles::void_hit()
{
    const std::chrono::milliseconds max_age = std::chrono::milliseconds( 50 );
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    while( !hit_animations.empty() && now - hit_animations.back().timestamp > max_age ) {
        hit_animations.pop_back();
    }

    if( hit_animations.empty() ) {
        do_draw_hit = false;
    }
}
bool cata_tiles::expire_hit_animations()
{
    if( !do_draw_hit ) {
        return false;
    }
    const size_t before = hit_animations.size();
    void_hit();
    return hit_animations.size() != before;
}
void cata_tiles::void_line()
{
    do_draw_line = false;
    is_target_line = false;
    line_pos = { -1, -1, -1 };
    line_endpoint_id.clear();
    line_trajectory.clear();
}
void cata_tiles::void_cursor()
{
    do_draw_cursor = false;
    cursors.clear();
    cursor_subtiles.clear();
}
void cata_tiles::void_highlight()
{
    do_draw_highlight = false;
    highlights.clear();
}
void cata_tiles::void_weather()
{
    do_draw_weather = false;
    weather_name.clear();
    anim_weather.vdrops.clear();
}
void cata_tiles::void_sct()
{
    do_draw_sct = false;
}

// --- Asynchronous SCT (Scrolling Combat Text) ---

effect_handle cata_tiles::init_sct( const tripoint_bub_ms &pos, const std::string &text,
                                    nc_color color, float duration_ms )
{
    sct_effect eff;
    eff.pos = pos;
    eff.text = text;
    eff.color = color;
    eff.duration_ms = duration_ms;
    eff.elapsed_ms = 0.0f;
    eff.screen_y_offset = 0.0f;
    m_sct_effects.push_back( std::move( eff ) );
    const effect_handle h = alloc_handle( effect_kind::sct );

    m_sct_effects.back().handle = h;
    return h;
}

void cata_tiles::advance_sct()
{
    if( m_sct_effects.empty() ) {
        m_sct_last_ms.reset();
        return;
    }
    const int64_t dt = capped_frame_dt_ms( m_sct_last_ms );
    if( dt <= 0 ) {
        return;
    }
    const float dt_s = static_cast<float>( dt ) / 1000.0f;
    map &here = get_map();
    for( auto it = m_sct_effects.begin(); it != m_sct_effects.end(); ) {
        it->elapsed_ms += static_cast<float>( dt );
        it->screen_y_offset -= it->rise_speed_px_per_s * dt_s;
        bool erase_this = it->elapsed_ms >= it->duration_ms;
        if( !erase_this && !here.inbounds( it->pos ) ) {
            erase_this = true;
        }
        if( erase_this ) {
            m_handle_index.erase( it->handle );
            it = m_sct_effects.erase( it );
        } else {
            ++it;
        }
    }
}

void cata_tiles::draw_sct_frame( int view_z,
                                 std::multimap<point, formatted_text> &overlay_strings )
{
    const bool use_font = get_option<bool>( "ANIMATION_SCT_USE_FONT" );
    for( const sct_effect &eff : m_sct_effects ) {
        if( eff.pos.z() != view_z ) {
            continue;
        }
        const float alpha = 1.0f - ( eff.elapsed_ms / eff.duration_ms );
        if( alpha <= 0.0f ) {
            continue;
        }

        const point screen_p = player_to_screen( eff.pos.xy() ) +
                               point( 0, static_cast<int>( eff.screen_y_offset ) );
        const int FG = eff.color.to_color_pair_index();

        if( use_font ) {
            overlay_strings.emplace(
                screen_p,
                formatted_text( eff.text, FG, text_alignment::center ) );
        } else {
            int cx = 0;
            for( const char ch : eff.text ) {
                const std::string generic_id = get_ascii_tile_id(
                                                   static_cast<uint32_t>( static_cast<unsigned char>( ch ) ), FG, -1 );
                if( tileset_ptr->find_tile_type( generic_id ) ) {
                    const point char_p = screen_p + point( cx * tile_width, 0 );
                    if( const std::optional<point> tile_p = tile_to_player( char_p ) ) {
                        draw_from_id_string( generic_id, TILE_CATEGORY::NONE, empty_string,
                                             tripoint_bub_ms( point_bub_ms( *tile_p ), eff.pos.z() ),
                                             0, 0, lit_level::LIT, false );
                    }
                }
                ++cx;
            }
        }
    }
}

// --- Handle system ---

effect_handle cata_tiles::alloc_handle( effect_kind kind )
{
    const effect_handle h = m_next_handle++;
    m_handle_index[h] = { kind };
    return h;
}

void cata_tiles::cancel_effect( effect_handle h )
{
    auto it = m_handle_index.find( h );
    if( it == m_handle_index.end() ) {
        return;
    }
    const effect_kind kind = it->second.kind;
    m_handle_index.erase( it );

    switch( kind ) {
        case effect_kind::explosion_light:
            for( auto e = m_explosion_lights.begin(); e != m_explosion_lights.end(); ++e ) {
                if( e->handle == h ) {
                    m_explosion_lights.erase( e );
                    return;
                }
            }
            break;
        case effect_kind::bullet:
            for( auto e = m_bullet_anims.begin(); e != m_bullet_anims.end(); ++e ) {
                if( e->handle == h ) {
                    m_bullet_anims.erase( e );
                    return;
                }
            }
            break;
        case effect_kind::creature_move:
            for( auto e = m_creature_anims.begin(); e != m_creature_anims.end(); ++e ) {
                if( e->second.handle == h ) {
                    m_creature_anims.erase( e );
                    return;
                }
            }
            break;
        case effect_kind::creature_hit:
            for( auto e = m_creature_hit_anims.begin(); e != m_creature_hit_anims.end(); ++e ) {
                if( e->second.handle == h ) {
                    m_creature_hit_anims.erase( e );
                    return;
                }
            }
            break;
        case effect_kind::creature_attack:
            for( auto e = m_creature_attack_anims.begin(); e != m_creature_attack_anims.end(); ++e ) {
                if( e->second.handle == h ) {
                    m_creature_attack_anims.erase( e );
                    return;
                }
            }
            break;
        case effect_kind::sct:
            for( auto e = m_sct_effects.begin(); e != m_sct_effects.end(); ++e ) {
                if( e->handle == h ) {
                    m_sct_effects.erase( e );
                    return;
                }
            }
            break;
        case effect_kind::highlight:
            for( auto e = m_highlights.begin(); e != m_highlights.end(); ++e ) {
                if( e->handle == h ) {
                    m_highlights.erase( e );
                    return;
                }
            }
            break;
    }
}

bool cata_tiles::any_tile_in_bubble( const std::vector<tripoint_bub_ms> &tiles ) const
{
    map &here = get_map();
    for( const tripoint_bub_ms &t : tiles ) {
        if( here.inbounds( t ) ) {
            return true;
        }
    }
    return false;
}

// --- Unified transient-effect advance ---

void cata_tiles::advance_all_transient_effects()
{
    advance_creature_move_anims();
    advance_explosion_lights();
    advance_bullet_anims();
    advance_sct();
    advance_highlights();
    advance_screen_shake_frame();
}

// --- Asynchronous highlight overlay ---

effect_handle cata_tiles::add_highlight( const tripoint_bub_ms &pos, float duration_ms )
{
    highlight_effect h;
    h.pos = pos;
    h.life_ms = duration_ms;
    m_highlights.push_back( h );
    const effect_handle hl = alloc_handle( effect_kind::highlight );

    m_highlights.back().handle = hl;
    return hl;
}

void cata_tiles::advance_highlights()
{
    if( m_highlights.empty() ) {
        m_highlights_last_ms.reset();
        return;
    }
    const int64_t dt = capped_frame_dt_ms( m_highlights_last_ms );
    if( dt <= 0 ) {
        return;
    }
    map &here = get_map();
    for( auto it = m_highlights.begin(); it != m_highlights.end(); ) {
        it->life_ms -= static_cast<float>( dt );
        bool erase_this = it->life_ms <= 0.0f;
        if( !erase_this && !here.inbounds( it->pos ) ) {
            erase_this = true;
        }
        if( erase_this ) {
            m_handle_index.erase( it->handle );
            it = m_highlights.erase( it );
        } else {
            ++it;
        }
    }
}

void cata_tiles::draw_highlights( int view_z )
{
    for( const highlight_effect &h : m_highlights ) {
        if( h.pos.z() != view_z ) {
            continue;
        }
        draw_from_id_string( "highlight", h.pos, 0, 0, lit_level::LIT, false );
    }
}

void cata_tiles::void_zones()
{
    do_draw_zones = false;
}
bool cata_tiles::void_async_anim()
{
    if( !do_draw_async_anim ) {
        return false;
    }
    do_draw_async_anim = false;
    async_anim_layer.clear();
    return true;
}
void cata_tiles::void_radiation_override()
{
    radiation_override.clear();
}
void cata_tiles::void_terrain_override()
{
    terrain_override.clear();
}
void cata_tiles::void_furniture_override()
{
    furniture_override.clear();
}
void cata_tiles::void_graffiti_override()
{
    graffiti_override.clear();
}
void cata_tiles::void_trap_override()
{
    trap_override.clear();
}
void cata_tiles::void_field_override()
{
    field_override.clear();
}
void cata_tiles::void_item_override()
{
    item_override.clear();
}
void cata_tiles::void_vpart_override()
{
    vpart_override.clear();
}
void cata_tiles::void_monster_override()
{
    monster_override.clear();
}

bool cata_tiles::has_draw_override( const tripoint_bub_ms &p ) const
{
    return radiation_override.find( p ) != radiation_override.end() ||
           terrain_override.find( p ) != terrain_override.end() ||
           furniture_override.find( p ) != furniture_override.end() ||
           graffiti_override.find( p ) != graffiti_override.end() ||
           trap_override.find( p ) != trap_override.end() ||
           field_override.find( p ) != field_override.end() ||
           item_override.find( p ) != item_override.end() ||
           vpart_override.find( p ) != vpart_override.end() ||
           monster_override.find( p ) != monster_override.end();
}

/* -- Animation Renders */
void cata_tiles::draw_explosion_frame()
{
    std::string exp_name = "explosion";
    int subtile = 0;
    int rotation = 0;

    for( int i = 1; i < exp_rad; ++i ) {
        subtile = corner;
        rotation = 0;

        draw_from_id_string( exp_name, exp_pos + point( -i, -i ),
                             subtile, rotation++, lit_level::LIT, nv_goggles_activated );
        draw_from_id_string( exp_name, exp_pos + point( -i, i ),
                             subtile, rotation++, lit_level::LIT, nv_goggles_activated );
        draw_from_id_string( exp_name, exp_pos + point( i, i ),
                             subtile, rotation++, lit_level::LIT, nv_goggles_activated );
        draw_from_id_string( exp_name, exp_pos + point( i, -i ),
                             subtile, rotation, lit_level::LIT, nv_goggles_activated );

        subtile = edge;
        for( int j = 1 - i; j < 0 + i; j++ ) {
            rotation = 0;
            draw_from_id_string( exp_name, exp_pos + point( j, -i ),
                                 subtile, rotation, lit_level::LIT, nv_goggles_activated );
            draw_from_id_string( exp_name, exp_pos + point( j, i ),
                                 subtile, rotation, lit_level::LIT, nv_goggles_activated );

            rotation = 1;
            draw_from_id_string( exp_name, exp_pos + point( -i, j ),
                                 subtile, rotation, lit_level::LIT, nv_goggles_activated );
            draw_from_id_string( exp_name, exp_pos + point( i, j ),
                                 subtile, rotation, lit_level::LIT, nv_goggles_activated );
        }
    }
}

void cata_tiles::draw_custom_explosion_frame()
{
    // TODO: Make the drawing code handle all the missing tiles: <^>v and *
    // TODO: Add more explosion tiles, like "strong explosion", so that it displays more info
    static const std::string exp_strong = "explosion";
    static const std::string exp_medium = "explosion_medium";
    static const std::string exp_weak = "explosion_weak";
    int subtile = 0;
    int rotation = 0;

    for( const auto &pr : custom_explosion_layer ) {
        const explosion_neighbors ngh = pr.second.neighborhood;
        const nc_color col = pr.second.color;

        switch( ngh ) {
            case N_NORTH:
            case N_SOUTH:
                subtile = edge;
                rotation = 1;
                break;
            case N_WEST:
            case N_EAST:
                subtile = edge;
                rotation = 0;
                break;
            case N_NORTH | N_SOUTH:
            case N_NORTH | N_SOUTH | N_WEST:
            case N_NORTH | N_SOUTH | N_EAST:
                subtile = edge;
                rotation = 1;
                break;
            case N_WEST | N_EAST:
            case N_WEST | N_EAST | N_NORTH:
            case N_WEST | N_EAST | N_SOUTH:
                subtile = edge;
                rotation = 0;
                break;
            case N_SOUTH | N_EAST:
                subtile = corner;
                rotation = 0;
                break;
            case N_NORTH | N_EAST:
                subtile = corner;
                rotation = 1;
                break;
            case N_NORTH | N_WEST:
                subtile = corner;
                rotation = 2;
                break;
            case N_SOUTH | N_WEST:
                subtile = corner;
                rotation = 3;
                break;
            case N_NO_NEIGHBORS:
            case N_WEST | N_EAST | N_NORTH | N_SOUTH:
                // Needs some special tile
                subtile = edge;
                break;
        }

        const tripoint_bub_ms &p = pr.first;
        std::string explosion_tile_id;
        // Use target sprite if exist, otherwise col will determine fallback sprite
        if( pr.second.tile_name &&
            find_tile_looks_like( *pr.second.tile_name, TILE_CATEGORY::NONE, "" ) ) {
            explosion_tile_id = *pr.second.tile_name;
        } else if( col == c_red ) {
            explosion_tile_id = exp_strong;
        } else if( col == c_yellow ) {
            explosion_tile_id = exp_medium;
        } else if( col == c_black ) {
            // c_black results in no fallback sprite
            return;
        } else {
            explosion_tile_id = exp_weak;
        }

        draw_from_id_string( explosion_tile_id, p, subtile, rotation, lit_level::LIT,
                             nv_goggles_activated );
    }
}
void cata_tiles::draw_explosion_light_frame( int view_z )
{
    if( m_explosion_lights.empty() ) {
        clear_shockwaves();
        return;
    }

    // Rebuilt fresh each frame from the live blast list (one ring per blast that
    // has a shockwave). Published for the present-time warp blit; this runs every
    // present frame with the current scroll, so player_to_screen + tile size give
    // exact pixel coordinates.
    std::vector<shockwave_state> shockwaves;
    const float tile_px = ( tile_width + tile_height ) * 0.5f;

    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    for( const active_explosion_light &blast : m_explosion_lights ) {
        // The blast is anchored to the z-level it fired on. If the view has since
        // moved to another level (stairs, elevator, looking up/down), don't paint
        // it onto an unrelated floor — it keeps advancing in time and ends normally,
        // it just isn't drawn here. The 2D player_to_screen mapping carries no z.
        if( blast.center.z() != view_z ) {
            continue;
        }
        const explosion_light_str_id &eff_id =
            blast.effect.is_empty() ? explosion_lights::default_blast : blast.effect;
        if( !eff_id.is_valid() ) {
            continue;
        }
        const explosion_light &eff = *eff_id;

        if( eff.shockwave && eff.shockwave_strength > 0.0f && blast.radius_tiles > 0.0f ) {
            const point c_scr = player_to_screen( blast.center.xy() );
            shockwave_state sw;
            sw.active = true;
            // Origin = middle of the epicentre tile (apex for line/cone).
            sw.center_x = static_cast<float>( c_scr.x ) + tile_width * 0.5f;
            sw.center_y = static_cast<float>( c_scr.y ) + tile_height * 0.5f;
            const float radius_px = blast.radius_tiles * tile_px;
            // Front sweeps out at shockwave_speed relative to the light's own front.
            sw.radius = blast.progress * eff.shockwave_speed * radius_px;
            sw.thickness = eff.shockwave_thickness * tile_px;
            // Shape: a radial ring for a disc blast; a flat front along the axis for
            // a line; an angular slice for a cone. circular_shockwave gates the disc;
            // otherwise the directional geometry stored on the blast is used.
            if( blast.circular_shockwave ) {
                sw.shape = shockwave_state::sw_shape::disc;
            } else {
                sw.shape = blast.shock_shape;
                // Axis from the origin toward the target, in screen pixels.
                const point t_scr = player_to_screen( blast.shock_target.xy() );
                const float ax = static_cast<float>( t_scr.x ) - static_cast<float>( c_scr.x );
                const float ay = static_cast<float>( t_scr.y ) - static_cast<float>( c_scr.y );
                const float alen = std::sqrt( ax * ax + ay * ay );
                if( alen > 1e-3f ) {
                    sw.axis_x = ax / alen;
                    sw.axis_y = ay / alen;
                }
                sw.half_angle = blast.shock_half_angle;
                // A line front is infinite across its axis unless bounded; without
                // this a beam warps the entire screen width. Confine it to a tube a
                // few tiles wide around the beam (cosine taper to the edge). Cones
                // are already bounded by their angular sector, so leave half_width 0.
                if( sw.shape == shockwave_state::sw_shape::line ) {
                    sw.half_width = std::max( sw.thickness, tile_px * 1.5f );
                }
            }
            // Envelope the strength over the blast's life so the front eases in and,
            // crucially, fades out instead of snapping off when the blast ends (a
            // constant strength followed by a hard cut reads as abrupt). t is the
            // blast's normalised progress; a quick attack then a smooth (squared)
            // release to zero.
            const float t = blast.end_progress > 0.0f
                            ? std::clamp( blast.progress / blast.end_progress, 0.0f, 1.0f )
                            : 1.0f;
            constexpr float attack = 0.12f;
            constexpr float release = 0.45f;
            const float rise = std::clamp( t / attack, 0.0f, 1.0f );
            float fall = std::clamp( ( 1.0f - t ) / release, 0.0f, 1.0f );
            fall *= fall; // ease the tail so it settles softly to zero
            const float env = rise * fall;
            sw.strength = eff.shockwave_strength * tile_px * env;
            if( sw.strength > 0.0f ) {
                shockwaves.push_back( sw );
            }
        }

        for( const auto &pr : blast.radial ) {
            // Stable per-tile seed (constant across frames): drives the wave-arrival
            // spread jitter and colour grain, so the wavefront edge is irregular but
            // doesn't crawl between frames. Cast to unsigned before multiplying so the
            // spatial hash wraps as intended rather than overflowing signed int (UB).
            const uint32_t tile_seed =
                static_cast<uint32_t>( pr.first.x() ) * 73856093U ^
                static_cast<uint32_t>( pr.first.y() ) * 19349663U;
            // Per-frame seed: drives the live flicker. Mix in the quantised progress
            // so the flicker animates without shimmering between sub-pixels.
            const uint32_t frame_q = static_cast<uint32_t>( blast.progress * 32.0f );
            const uint32_t frame_seed = tile_seed ^ ( frame_q * 83492791U );

            const explosion_light_sample s =
                eff.sample( pr.second, blast.progress, tile_seed, frame_seed, blast.radius_tiles );
            if( s.a == 0 ) {
                continue;
            }

            const point scr = player_to_screen( pr.first.xy() );
            SDL_Rect draw_rect;
            draw_rect.x = scr.x;
            draw_rect.y = scr.y;
            draw_rect.w = tile_width;
            draw_rect.h = tile_height;

            const SDL_Color col{ s.r, s.g, s.b, s.a };
            geometry->rect( renderer, draw_rect, col );
        }
    }
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );

    // Cap the number of concurrent shockwave fronts. The present-time warp blit
    // costs O(grid_vertices * shockwaves) trig calls every frame, so a full-auto
    // energy burst (one front per shot, all live at once) can spike frame time for
    // a few hundred ms. Past the cap, keep only the strongest fronts — strength
    // dominates the visible distortion, and the dropped weak ones are imperceptible
    // anyway. Threshold is generous so normal play (a blast or two) never clips.
    constexpr size_t max_shockwaves = 6;
    if( shockwaves.size() > max_shockwaves ) {
        std::partial_sort( shockwaves.begin(), shockwaves.begin() + max_shockwaves,
        shockwaves.end(), []( const shockwave_state & a, const shockwave_state & b ) {
            return a.strength > b.strength;
        } );
        shockwaves.resize( max_shockwaves );
    }
    set_shockwaves( std::move( shockwaves ) );
}
void cata_tiles::draw_bullet_frame()
{
    for( size_t i = 0; i < bul_pos.size(); ++i ) {
        draw_from_id_string( bul_id[i], TILE_CATEGORY::BULLET, empty_string, bul_pos[i], 0,
                             bul_rotation[i], lit_level::LIT, false );
    }
}
void cata_tiles::draw_bullet_anim_frame( int view_z )
{
    for( const active_bullet_anim &anim : m_bullet_anims ) {
        // Not yet started (still in its burst-stagger delay): draw nothing.
        if( anim.start_delay_ms > 0.0f ) {
            continue;
        }
        if( anim.as_line ) {
            // Whole gun-line: every visible point of the flight path, at once.
            for( size_t i = 0; i < anim.points.size(); ++i ) {
                if( anim.points[i].z() != view_z ) {
                    continue;
                }
                draw_from_id_string( anim.sprites[i], TILE_CATEGORY::BULLET, empty_string,
                                     anim.points[i], 0, anim.rotations[i], lit_level::LIT, false );
            }
        } else {
            // Moving dot: just the current head point, clamped to the path.
            const size_t idx = std::min( static_cast<size_t>( anim.head ),
                                         anim.points.size() - 1 );
            if( anim.points[idx].z() != view_z ) {
                continue;
            }
            draw_from_id_string( anim.sprites[idx], TILE_CATEGORY::BULLET, empty_string,
                                 anim.points[idx], 0, anim.rotations[idx], lit_level::LIT, false );
        }
    }
}
void cata_tiles::void_bullet_anim()
{
    for( const active_bullet_anim &a : m_bullet_anims ) {
        m_handle_index.erase( a.handle );
    }
    m_bullet_anims.clear();
    m_bullet_anim_last_ms.reset();
}
void cata_tiles::draw_hit_frame()
{
    const std::string hit_overlay = "animation_hit";

    for( const hit_animation &hit : hit_animations ) {
        const shared_ptr_fast<Creature> creature = hit.creature_ptr.lock();
        if( !creature ) {
            continue; // creature gone, skip this hit
        }
        const tripoint_bub_ms draw_pos = creature->pos_bub();

        draw_from_id_string( hit_overlay, draw_pos, 0, 0, lit_level::LIT, false );
    }
}
void cata_tiles::draw_line()
{
    map &here = get_map();

    if( line_trajectory.empty() ) {
        return;
    }
    static std::string line_overlay = "animation_line";
    if( !is_target_line || get_player_view().sees( here, line_pos ) ) {
        for( auto it = line_trajectory.begin(); it != line_trajectory.end() - 1; ++it ) {
            draw_from_id_string( line_overlay, *it, 0, 0, lit_level::LIT, false );
        }
    }

    draw_from_id_string( line_endpoint_id, line_trajectory.back(), 0, 0, lit_level::LIT, false );
}
void cata_tiles::draw_cursor()
{
    for( const tripoint_bub_ms &p : cursors ) {
        draw_from_id_string( "cursor", p, 0, 0, lit_level::LIT, false );
        const auto sub_it = cursor_subtiles.find( p );
        if( sub_it != cursor_subtiles.end() && !is_isometric() ) {
            flush_sprite_shader_for_untextured_draw();
            const point tl = player_to_screen( p.xy() );
            const int sw = std::max( 6, tile_width / 8 );
            const int sh = std::max( 6, tile_height / 8 );
            const point center_px( tl.x + sub_it->second.x * tile_width / 8 + tile_width / 16,
                                   tl.y + sub_it->second.y * tile_height / 8 + tile_height / 16 );
            const SDL_Rect sub_rect{ center_px.x - sw / 2, center_px.y - sh / 2, sw, sh };
            SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
            GetRenderDrawBlendMode( renderer, saved_blend );
            SDL_Color saved_color{ 0, 0, 0, 255 };
            SDL_GetRenderDrawColor( renderer.get(), &saved_color.r, &saved_color.g, &saved_color.b,
                                    &saved_color.a );
            on_out_of_scope restore_state( [this, saved_blend, saved_color]() {
                SetRenderDrawBlendMode( renderer, saved_blend );
                SetRenderDrawColor( renderer, saved_color.r, saved_color.g, saved_color.b,
                                    saved_color.a );
            } );
            SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
            const SDL_Rect outer{ sub_rect.x - 1, sub_rect.y - 1, sub_rect.w + 2, sub_rect.h + 2 };
            SetRenderDrawColor( renderer, 0, 0, 0, 200 );
            RenderDrawRect( renderer, &outer );
            geometry->rect( renderer, sub_rect, SDL_Color{ 64, 255, 110, 96 } );
            SetRenderDrawColor( renderer, 64, 255, 110, 255 );
            RenderDrawRect( renderer, &sub_rect );
            const int arm = std::max( 3, tile_width / 10 );
            const SDL_Color tick_col{ 64, 255, 110, 220 };
            geometry->rect( renderer, SDL_Rect{ sub_rect.x - arm, center_px.y, arm, 1 }, tick_col );
            geometry->rect( renderer, SDL_Rect{ sub_rect.x + sub_rect.w, center_px.y, arm, 1 }, tick_col );
            geometry->rect( renderer, SDL_Rect{ center_px.x, sub_rect.y - arm, 1, arm }, tick_col );
            geometry->rect( renderer, SDL_Rect{ center_px.x, sub_rect.y + sub_rect.h, 1, arm }, tick_col );
        }
    }
}
void cata_tiles::draw_highlight()
{
    for( const tripoint_bub_ms &p : highlights ) {
        draw_from_id_string( "highlight", p, 0, 0, lit_level::LIT, false );
    }
}
void cata_tiles::draw_weather_frame()
{

    for( auto &vdrop : anim_weather.vdrops ) {
        // TODO: Z-level awareness if weather ever happens on anything but z-level 0.
        point p( vdrop.first, vdrop.second );
        if( !is_isometric() ) {
            // currently in ASCII screen coordinates
            const std::optional temp = tile_to_player( p );
            if( !temp.has_value() ) {
                continue;
            }
            p = temp.value();
        }
        const tripoint_bub_ms pos( point_bub_ms( p ), 0 );
        draw_from_id_string( weather_name, TILE_CATEGORY::WEATHER, empty_string, pos, 0, 0,
                             lit_level::LIT, nv_goggles_activated );
    }
}

void cata_tiles::draw_sct_frame( std::multimap<point, formatted_text> &overlay_strings )
{
    const bool use_font = get_option<bool>( "ANIMATION_SCT_USE_FONT" );
    tripoint_bub_ms player_pos = get_player_character().pos_bub();

    for( const scrollingcombattext::cSCT &sct : SCT.vSCT ) {
        const point iD( sct.getPosX(), sct.getPosY() );
        const int full_text_length = utf8_width( sct.getText() );

        point iOffset;

        for( int j = 0; j < 2; ++j ) {
            std::string sText = sct.getText( ( j == 0 ) ? "first" : "second" );
            int FG = msgtype_to_tilecolor( sct.getMsgType( ( j == 0 ) ? "first" : "second" ),
                                           sct.getStep() >= scrollingcombattext::iMaxSteps / 2 );

            if( use_font ) {
                const direction direction = sct.getDirection();
                // Compensate for string length offset added at SCT creation
                // (it will be readded using font size and proper encoding later).
                const int direction_offset = ( -displace_XY( direction ).x + 1 ) *
                                             full_text_length / 2;

                overlay_strings.emplace(
                    player_to_screen( iD + point_bub_ms( direction_offset, 0 ) ),
                    formatted_text( sText, FG, direction ) );
            } else {
                for( char &it : sText ) {
                    const std::string generic_id = get_ascii_tile_id( it, FG, -1 );

                    if( tileset_ptr->find_tile_type( generic_id ) ) {
                        draw_from_id_string( generic_id, TILE_CATEGORY::NONE, empty_string,
                                             iD + tripoint_bub_ms( point_bub_ms( iOffset ), player_pos.z() ),
                                             0, 0, lit_level::LIT, false );
                    }

                    if( is_isometric() ) {
                        iOffset.y++;
                    }
                    iOffset.x++;
                }
            }
        }
    }
}

void cata_tiles::draw_zones_frame()
{
    tripoint_bub_ms player_pos = get_player_character().pos_bub();
    for( int iY = zone_start.y(); iY <= zone_end.y(); ++ iY ) {
        for( int iX = zone_start.x(); iX <= zone_end.x(); ++iX ) {
            draw_from_id_string( "highlight", TILE_CATEGORY::NONE, empty_string,
                                 tripoint_bub_ms( iX, iY, player_pos.z() ) + zone_offset.xy(),
                                 0, 0, lit_level::LIT, false );
        }
    }

}

void cata_tiles::draw_async_anim()
{
    // game::draw_async_anim can be called multiple times, storing each animation to be played in async_anim_layer
    // Iterate through every tripoint-tileid pair in async_anim_layer
    for( const auto &anim : async_anim_layer ) {
        const tripoint_bub_ms p = anim.first;
        const std::string tile_id = anim.second;
        // Only draw if sprite found
        if( find_tile_looks_like( tile_id, TILE_CATEGORY::NONE, "" ) ) {
            draw_from_id_string( tile_id, p, 0, 0, lit_level::LIT, nv_goggles_activated );
        }
    }
}

void cata_tiles::draw_footsteps_frame( const tripoint_bub_ms &center )
{
    static const std::string id_footstep = "footstep";
    static const std::string id_footstep_above = "footstep_above";
    static const std::string id_footstep_below = "footstep_below";

    const tile_type *tl_above = tileset_ptr->find_tile_type( id_footstep_above );
    const tile_type *tl_below = tileset_ptr->find_tile_type( id_footstep_below );

    for( const tripoint_bub_ms &pos : sounds::get_footstep_markers() ) {
        if( pos.z() > center.z() && tl_above ) {
            draw_from_id_string( id_footstep_above, pos, 0, 0, lit_level::LIT, false );
        } else if( pos.z() < center.z() && tl_below ) {
            draw_from_id_string( id_footstep_below, pos, 0, 0, lit_level::LIT, false );
        } else {
            draw_from_id_string( id_footstep, pos, 0, 0, lit_level::LIT, false );
        }
    }
}
/* END OF ANIMATION FUNCTIONS */

void cata_tiles::tile_loading_report_dups()
{

    std::vector<std::string> dups_list;
    const std::unordered_set<std::string> &dups_set = tileset_ptr->get_duplicate_ids();
    std::copy( dups_set.begin(), dups_set.end(), std::back_inserter( dups_list ) );
    // NOLINTNEXTLINE(cata-use-localized-sorting)
    std::sort( dups_list.begin(), dups_list.end() );

    std::string res;
    for( const std::string &s : dups_list ) {
        res += s;
        res += " ";
    }
    DebugLog( D_INFO, DC_ALL ) << "Have duplicates: " << res;
}

void cata_tiles::init_light()
{
    g->reset_light_level();
}

void cata_tiles::get_terrain_rota_subtile( const tripoint_bub_ms &p, int &rota, int &subtile )
{
    rota = 0;
    subtile = 0;
    map &here = get_map();
    const ter_id &t = here.ter( p );
    if( !t ) {
        return;
    }
    const std::bitset<NUM_TERCONN> &connect_group = t.obj().connect_to_groups;
    const std::bitset<NUM_TERCONN> &rotate_group = t.obj().rotate_to_groups;
    if( connect_group.any() ) {
        map::get_connect_values( p, subtile, rota, connect_group, rotate_group, {} );
    } else {
        map::get_terrain_orientation( p, rota, subtile, {}, {}, rotate_group );
    }
}

void cata_tiles::get_furniture_rota_subtile( const tripoint_bub_ms &p, int &rota, int &subtile )
{
    rota = 0;
    subtile = 0;
    map &here = get_map();
    const furn_id &f = here.furn( p );
    if( !f ) {
        return;
    }
    const std::bitset<NUM_TERCONN> &connect_group = f.obj().connect_to_groups;
    const std::bitset<NUM_TERCONN> &rotate_group = f.obj().rotate_to_groups;
    if( connect_group.any() ) {
        map::get_furn_connect_values( p, subtile, rota, connect_group, rotate_group, {} );
    } else {
        const std::array<int, 4> neighborhood = {
            static_cast<int>( here.furn( p + point::south ) ),
            static_cast<int>( here.furn( p + point::east ) ),
            static_cast<int>( here.furn( p + point::west ) ),
            static_cast<int>( here.furn( p + point::north ) )
        };
        map::get_tile_values_with_ter( p, f.to_i(), neighborhood, subtile, rota, rotate_group );
    }
}

void cata_tiles::get_field_rota_subtile_3d( int field_id, const std::array<int, 4> &neighborhood,
        int &subtile, int &rotation )
{
    // exactly the call draw_field_or_item makes for its field connection shape
    map::get_tile_values( field_id, neighborhood, subtile, rotation, 0 );
}

void cata_tiles::do_tile_loading_report()
{
    DebugLog( D_INFO, DC_ALL ) << "Loaded tileset: " << tileset_ptr->get_tileset_id();

    if( !g->is_core_data_loaded() ) {
        // There's nothing to do anymore without the core data.
        return;
    }

    tile_loading_report_seq_types( vehicles::parts::get_all(), TILE_CATEGORY::VEHICLE_PART, "vp_" );
    tile_loading_report_count<ter_t>( ter_t::count(), TILE_CATEGORY::TERRAIN );

    std::map<itype_id, const itype *> items;
    for( const itype *e : item_controller->all() ) {
        items.emplace( e->get_id(), e );
    }
    tile_loading_report_map( items, TILE_CATEGORY::ITEM );

    tile_loading_report_count<furn_t>( furn_t::count(), TILE_CATEGORY::FURNITURE );
    tile_loading_report_count<trap>( trap::count(), TILE_CATEGORY::TRAP );
    tile_loading_report_count<field_type>( field_type::count(), TILE_CATEGORY::FIELD );

    // TODO: LIGHTING

    tile_loading_report_seq_types( MonsterGenerator::generator().get_all_mtypes(),
                                   TILE_CATEGORY::MONSTER );

    // TODO: BULLET
    // TODO: HIT_ENTITY
    std::vector<std::string> weather_overlays;
    for( const weather_type &weather : weather_types::get_all() ) {
        weather_overlays.emplace_back( weather.tiles_animation );
    }
    std::sort( weather_overlays.begin(), weather_overlays.end() );
    weather_overlays.erase( std::unique( weather_overlays.begin(), weather_overlays.end() ),
                            weather_overlays.end() );
    tile_loading_report_seq_ids( weather_overlays, TILE_CATEGORY::WEATHER );
    tile_loading_report_seq_types( weather_types::get_all(), TILE_CATEGORY::OVERMAP_WEATHER );

    std::vector<oter_type_str_id> oter_types;
    for( const oter_t &oter : overmap_terrains::get_all() ) {
        oter_types.push_back( oter.get_type_id() );
    }
    std::sort( oter_types.begin(), oter_types.end() );
    oter_types.erase( std::unique( oter_types.begin(), oter_types.end() ), oter_types.end() );
    tile_loading_report_seq_ids( oter_types, TILE_CATEGORY::OVERMAP_TERRAIN );

    std::vector<std::string> oter_vision_levels;
    for( const oter_vision &level : oter_vision::get_all() ) {
        oter_vision_levels.push_back( level.get_id().str() + "$" +
                                      io::enum_to_string( om_vision_level::details ) );
        oter_vision_levels.push_back( level.get_id().str() + "$" +
                                      io::enum_to_string( om_vision_level::outlines ) );
        oter_vision_levels.push_back( level.get_id().str() + "$" +
                                      io::enum_to_string( om_vision_level::vague ) );
    }
    tile_loading_report_seq_ids( oter_vision_levels, TILE_CATEGORY::OVERMAP_VISION_LEVEL );

    std::vector<map_extra_id> map_extra_ids = MapExtras::get_all_function_names();
    map_extra_ids.erase(
        std::remove_if( map_extra_ids.begin(), map_extra_ids.end(),
    []( const map_extra_id & id ) {
        return id->visibility == map_extra_visibility::none;
    } ), map_extra_ids.end() );
    tile_loading_report_seq_ids( map_extra_ids, TILE_CATEGORY::MAP_EXTRA );

    // TODO: OVERMAP_NOTE

    static_assert( static_cast<int>( TILE_CATEGORY::last ) == 17,
                   "If you add more tile categories then update this tile loading report and then "
                   "increment the value in this static_assert accordingly" );

    tile_loading_report_dups();

    // needed until DebugLog ostream::flush bugfix lands
    DebugLog( D_INFO, DC_ALL );
}

template<typename Iter, typename Func>
void cata_tiles::lr_generic( Iter begin, Iter end, Func id_func, TILE_CATEGORY category,
                             const std::string &prefix )
{
    std::string missing_list;
    std::string missing_with_looks_like_list;
    for( ; begin != end; ++begin ) {
        const std::string id_string = id_func( begin );

        if( !tileset_ptr->find_tile_type( prefix + id_string ) &&
            !find_tile_looks_like( id_string, category, "" ) ) {
            missing_list.append( id_string + " " );
        } else if( !tileset_ptr->find_tile_type( prefix + id_string ) ) {
            missing_with_looks_like_list.append( id_string + " " );
        }
    }
    const std::string &category_name = TILE_CATEGORY_IDS[static_cast<size_t>( category )];
    DebugLog( D_INFO, DC_ALL ) << "Missing " << category_name << ": " << missing_list;
    DebugLog( D_INFO, DC_ALL ) << "Missing " << category_name <<
                               " (but looks_like tile exists): " << missing_with_looks_like_list;
}

template <typename maptype>
void cata_tiles::tile_loading_report_map( const maptype &tiletypemap, TILE_CATEGORY category,
        const std::string &prefix )
{
    lr_generic( tiletypemap.begin(), tiletypemap.end(),
    []( const decltype( tiletypemap.begin() ) & v ) {
        // c_str works for std::string and for string_id!
        return v->first.c_str();
    }, category, prefix );
}

template <typename Sequence>
void cata_tiles::tile_loading_report_seq_types( const Sequence &tiletypes, TILE_CATEGORY category,
        const std::string &prefix )
{
    lr_generic( tiletypes.begin(), tiletypes.end(),
    []( const decltype( tiletypes.begin() ) & v ) {
        return v->id.c_str();
    }, category, prefix );
}

template <typename Sequence>
void cata_tiles::tile_loading_report_seq_ids( const Sequence &tiletypes, TILE_CATEGORY category,
        const std::string &prefix )
{
    lr_generic( tiletypes.begin(), tiletypes.end(),
    []( const decltype( tiletypes.begin() ) & v ) {
        // c_str works for std::string and for string_id!
        return v->c_str();
    }, category, prefix );
}

template <typename base_type>
void cata_tiles::tile_loading_report_count( const size_t count, TILE_CATEGORY category,
        const std::string &prefix )
{
    lr_generic( static_cast<size_t>( 0 ), count,
    []( const size_t i ) {
        return int_id<base_type>( i ).id().str();
    }, category, prefix );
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
        // First default renderer name we will put first on the list. We can use it later as
        // default value.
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

std::vector<options_manager::id_and_option> cata_tiles::build_gpu_backend_list()
{
    static const std::map<std::string, translation> known_names = {
        { "direct3d12", to_translation( "GPU backend", "Direct3D 12" ) },
        { "metal", to_translation( "GPU backend", "Metal" ) },
        { "vulkan", to_translation( "GPU backend", "Vulkan" ) },
    };
    std::vector<options_manager::id_and_option> backends = {
        { "auto", to_translation( "GPU backend", "Automatic" ) }
    };
    const int num_drivers = GetNumGPUDrivers();
    for( int i = 0; i < num_drivers; i++ ) {
        const std::string name = GetGPUDriverName( i );
        if( name.empty() ) {
            continue;
        }
        const auto known = known_names.find( name );
        backends.emplace_back( name, known != known_names.end() ? known->second : no_translation( name ) );
    }
    return backends;
}

std::vector<options_manager::id_and_option> cata_tiles::build_display_list()
{
    std::vector<options_manager::id_and_option> display_names;
    std::vector<options_manager::id_and_option> default_display_names = {
        { "0", to_translation( "Display 0" ) }
    };

    const int numdisplays = GetNumVideoDisplays();
    display_names.reserve( numdisplays );
    for( int i = 0 ; i < numdisplays ; i++ ) {
        display_names.emplace_back( std::to_string( i ),
                                    no_translation( GetDisplayName( i ) ) );
    }

    return display_names.empty() ? default_display_names : display_names;
}

#endif // SDL_TILES
