#if defined(TILES)
#include "legacy_frontends/sdl/tileset_loader.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/overlay_ordering.h"
#include "domains/systems/path_info.h"
#include "domains/worldgen/mod_tileset.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/sdl/sdltiles.h"

#define dbg(x) DebugLog((x),D_SDL) << __FILE__ << ":" << __LINE__ << ": "

static const std::string ITEM_HIGHLIGHT( "highlight_item" );

namespace
{

void get_tile_information( const cata_path &config_path, std::string &json_path,
                           std::string &tileset_path, std::string &layering_path )
{
    const std::string default_json = PATH_INFO::defaulttilejson();
    const std::string default_tileset = PATH_INFO::defaulttilepng();
    const std::string default_layering = PATH_INFO::defaultlayeringjson();

    // Get JSON and TILESET vars from config
    const auto reader = [&]( std::istream & fin ) {
        while( !fin.eof() ) {
            std::string sOption;
            fin >> sOption;

            if( string_starts_with( sOption, "JSON" ) ) {
                fin >> json_path;
                dbg( D_INFO ) << "JSON path set to [" << json_path << "].";
            } else if( string_starts_with( sOption, "TILESET" ) ) {
                fin >> tileset_path;
                dbg( D_INFO ) << "TILESET path set to [" << tileset_path << "].";
            } else if( string_starts_with( sOption, "LAYERING" ) ) {
                fin >> layering_path;
                dbg( D_INFO ) << "LAYERING path set to [" << layering_path << "].";
            } else {
                getline( fin, sOption );
            }
        }
    };

    if( !read_from_file( config_path, reader ) ) {
        json_path = default_json;
        tileset_path = default_tileset;
        layering_path = default_layering;
    }

    if( json_path.empty() ) {
        json_path = default_json;
        dbg( D_INFO ) << "JSON set to default [" << json_path << "].";
    }
    if( tileset_path.empty() ) {
        tileset_path = default_tileset;
        dbg( D_INFO ) << "TILESET set to default [" << tileset_path << "].";
    }
    if( layering_path.empty() ) {
        layering_path = default_layering;
        dbg( D_INFO ) << "TILESET set to default [" << layering_path << "].";
    }
}

void resolve_tileset_paths( const std::string &tileset_id, std::string &json_conf,
                            std::string &tileset_path, std::string &layering,
                            cata_path &tileset_root )
{
    const auto tset_iter = TILESETS.find( tileset_id );
    if( tset_iter != TILESETS.end() ) {
        tileset_root = tset_iter->second;
        dbg( D_INFO ) << '"' << tileset_id << '"' << " tileset: found config file path: " <<
                      tileset_root;
        get_tile_information( tileset_root / PATH_INFO::tileset_conf(),
                              json_conf, tileset_path, layering );
        dbg( D_INFO ) << "Current tileset is: " << tileset_id;
    } else {
        dbg( D_ERROR ) << "Tileset \"" << tileset_id << "\" from options is invalid";
        json_conf = PATH_INFO::defaulttilejson();
        tileset_path = PATH_INFO::defaulttilepng();
        layering = PATH_INFO::defaultlayeringjson();
    }
}

template<typename ParseAtlasesFn>
void load_mod_tileset_json_file( const mod_tileset &mts, const cata_path &json_path,
                                 const cata_path &tileset_root, const cata_path &img_path,
                                 const bool pump_events, ParseAtlasesFn &&parse_atlases_fn )
{
    dbg( D_INFO ) << "Attempting to Load JSON file " << json_path;
    std::optional<JsonValue> mod_config_json_opt = json_loader::from_path_opt( json_path );
    if( !mod_config_json_opt.has_value() ) {
        throw std::runtime_error( std::string( "Failed to open tile info json: " ) +
                                  json_path.generic_u8string() );
    }
    JsonValue &mod_config_json = *mod_config_json_opt;
    const auto mark_visited = []( const JsonObject & jobj ) {
        jobj.get_string_array( "compatibility" );
    };
    if( !mod_config_json.test_array() ) {
        JsonObject mod_config = mod_config_json.get_object();
        mark_visited( mod_config );
        parse_atlases_fn( mod_config, tileset_root, img_path, pump_events );
        return;
    }
    int num_in_file = 1;
    for( const JsonObject mod_config : mod_config_json.get_array() ) {
        if( mod_config.get_string( "type" ) != "mod_tileset" ) {
            continue;
        }
        mark_visited( mod_config );
        if( num_in_file == mts.num_in_file() ) {
            if( mod_config.has_member( "compatibility" ) ) {
                mod_config.get_member( "compatibility" );
            }
            parse_atlases_fn( mod_config, tileset_root, img_path, pump_events );
            break;
        }
        num_in_file++;
    }
}

} // namespace

void tileset_cache::loader::apply_tile_info_config( const JsonObject &config, tileset &ts )
{
    if( !config.has_member( "tile_info" ) ) {
        config.throw_error( "\"tile_info\" missing" );
    }
    for( const JsonObject curr_info : config.get_array( "tile_info" ) ) {
        ts.tile_height = curr_info.get_int( "height" );
        ts.tile_width = curr_info.get_int( "width" );
        ts.max_tile_extent = half_open_rectangle<point>( point::zero, { ts.tile_width, ts.tile_height } );
        ts.zlevel_height = curr_info.get_int( "zlevel_height", 0 );
        ts.tile_isometric = curr_info.get_bool( "iso", false );
        ts.tile_pixelscale = curr_info.get_float( "pixelscale", 1.0f );
        ts.prevent_occlusion_min_dist = curr_info.get_float( "retract_dist_min", -1.0f );
        ts.prevent_occlusion_max_dist = curr_info.get_float( "retract_dist_max", 0.0f );
    }
}

void tileset_cache::loader::finalize_loaded_tiles( tileset &ts, const int offset, const bool terrain,
        const std::function<void( weighted_int_list<std::vector<int>> & )> &prune_fn )
{
    for( auto it = ts.tile_ids.begin(); it != ts.tile_ids.end(); ) {
        tile_type &td = it->second;
        prune_fn( td.fg );
        prune_fn( td.bg );
        if( td.bg.empty() && td.fg.empty() ) {
            dbg( D_ERROR ) << "tile " << it->first << " has no (valid) foreground nor background";
            ts.tile_ids.erase( it++ );
        } else {
            ++it;
        }
    }
    if( !ts.find_tile_type( terrain ? "unknown_terrain" : "unknown" ) ) {
        dbg( D_ERROR ) << "The tileset you're using has no '"
                       << ( terrain ? "unknown_terrain" : "unknown" ) << "' tile defined!";
    }
    if( !ts.find_tile_type( ITEM_HIGHLIGHT ) ) {
        const int reserved_index = offset;
        ts.set_default_item_highlight_index( reserved_index );
        ts.tile_ids[ITEM_HIGHLIGHT].fg.add( std::vector<int>( {reserved_index} ), 1 );
    } else {
        ts.set_default_item_highlight_index( std::nullopt );
    }
}

atlas_upload_interrupt tileset_cache::loader::load( const std::string &tileset_id,
        const bool precheck, const bool pump_events, const bool terrain,
        const uint64_t renderer_instance_generation, const uint64_t gpu_textures_generation,
        const atlas_upload_poll &poll, atlas_replay_quarantine *const quarantine )
{
    std::string json_conf;
    std::string layering;
    std::string tileset_path;
    cata_path tileset_root;
    resolve_tileset_paths( tileset_id, json_conf, tileset_path, layering, tileset_root );

    cata_path json_path = tileset_root / std::filesystem::u8path( json_conf );
    const cata_path img_path = tileset_root / std::filesystem::u8path( tileset_path );
    const cata_path layering_path = tileset_root / std::filesystem::u8path( layering );

    dbg( D_INFO ) << "Attempting to Load LAYERING file " << layering_path;
    std::ifstream layering_file( layering_path.get_unrelative_path(),
                                 std::ifstream::in | std::ifstream::binary );
    const bool has_layering = layering_file.good();

    dbg( D_INFO ) << "Attempting to Load JSON file " << json_path;
    std::optional<JsonValue> config_json = json_loader::from_path_opt( json_path );
    if( !config_json.has_value() ) {
        throw std::runtime_error( std::string( "Failed to open tile info json: " ) +
                                  json_path.generic_u8string() );
    }
    JsonObject config = ( *config_json ).get_object();
    config.allow_omitted_members();
    apply_tile_info_config( config, ts );

    if( precheck ) {
        config.allow_omitted_members();
        ts.set_upload_generations( renderer_instance_generation, gpu_textures_generation );
        return atlas_upload_interrupt::none;
    }

    ts.clear();
    offset = 0;
    parse_atlases( config, tileset_root, img_path, pump_events );

    const auto parse_fn = [this]( const JsonObject & cfg, const cata_path & root,
    const cata_path & img, const bool pump ) {
        parse_atlases( cfg, root, img, pump );
    };
    for( const mod_tileset &mts : all_mod_tilesets ) {
        sprite_id_offset = offset;
        tileset_root = mts.get_base_path();
        json_path = mts.get_full_path();
        if( !mts.is_compatible( tileset_id ) ) {
            dbg( D_ERROR ) << "Mod tileset in \"" << json_path << "\" is not compatible with \""
                           << tileset_id << "\".";
            continue;
        }
        if( mts.is_native() ) {
            dbg( D_INFO ) << "Attempting to Load Lua-first Mod tileset '"
                          << mts.native_definition().id << "'";
            parse_native_atlases( mts.native_definition(), tileset_root, pump_events );
            continue;
        }
        load_mod_tileset_json_file( mts, json_path, tileset_root, img_path, pump_events,
                                    parse_fn );
    }

    for( const platform_sprite_sheet &sheet : platform_sprite_sheets() ) {
        sprite_id_offset = offset;
        sprite_width = sheet.frame_width;
        sprite_height = sheet.frame_height;
        sprite_offset = point::zero;
        sprite_offset_retracted = point::zero;
        sprite_pixelscale = sheet.pixelscale;
        R = -1;
        G = -1;
        B = -1;
        dbg( D_INFO ) << "Attempting to load Platform sprite sheet " << sheet.image_path;
        read_image_dimensions( sheet.image_path, R, G, B );
        if( size < static_cast<int>( sheet.frame_ids.size() ) ) {
            throw std::runtime_error( "Platform sprite sheet '" + sheet.id +
                                      "' does not contain every declared frame" );
        }
        for( std::size_t frame = 0; frame < sheet.frame_ids.size(); ++frame ) {
            tile_type tile;
            tile.pixelscale = sprite_pixelscale;
            tile.fg.add( std::vector<int>( { sprite_id_offset + static_cast<int>( frame ) } ), 1 );
            ts.create_tile_type( sheet.frame_ids[frame], std::move( tile ) );
        }
        offset += size;
    }

    finalize_loaded_tiles( ts, offset, terrain, [this]( weighted_int_list<std::vector<int>> &vs ) {
        process_variations_after_loading( vs );
    } );
    ts.tileset_id = tileset_id;
    if( has_layering ) {
        JsonValue layering_json = json_loader::from_path( layering_path );
        JsonObject layer_config = layering_json.get_object();
        layer_config.allow_omitted_members();
        if( !layer_config.has_member( "variants" ) ) {
            layer_config.throw_error( "\"variants\" missing" );
        }
        load_layers( layer_config );
    }

    const std::optional<atlas_bake_plan> plan = resolve_atlas_bake_plan( memory_map_mode );
    if( !plan ) {
        return atlas_upload_interrupt::shader_boundary_lost;
    }
    return upload_atlases( ts, renderer, memory_map_mode, filter_fingerprint, *plan,
                           ts.get_atlas_descriptors(), renderer_instance_generation,
                           gpu_textures_generation, pump_events, poll, quarantine );
}

void tileset_cache::loader::parse_atlases( const JsonObject &config,
        const cata_path &tileset_root,
        const cata_path &img_path, const bool pump_events )
{
    if( config.has_array( "tiles-new" ) ) {
        for( const JsonObject tile_part_def : config.get_array( "tiles-new" ) ) {
            const cata_path tileset_image_path = tileset_root / tile_part_def.get_string( "file" );
            R = -1;
            G = -1;
            B = -1;
            if( tile_part_def.has_object( "transparency" ) ) {
                JsonObject tra = tile_part_def.get_object( "transparency" );
                R = tra.get_int( "R" );
                G = tra.get_int( "G" );
                B = tra.get_int( "B" );
            }
            sprite_width = tile_part_def.get_int( "sprite_width", ts.tile_width );
            sprite_height = tile_part_def.get_int( "sprite_height", ts.tile_height );
            sprite_offset.x = tile_part_def.get_int( "sprite_offset_x", 0 );
            sprite_offset.y = tile_part_def.get_int( "sprite_offset_y", 0 );
            sprite_offset_retracted.x = tile_part_def.get_int( "sprite_offset_x_retracted", sprite_offset.x );
            sprite_offset_retracted.y = tile_part_def.get_int( "sprite_offset_y_retracted", sprite_offset.y );
            sprite_pixelscale = tile_part_def.get_float( "pixelscale", 1.0 );
            ts.max_tile_extent = half_open_rectangle<point> {
                {
                    std::min( { ts.max_tile_extent.p_min.x, sprite_offset.x, sprite_offset_retracted.x } ),
                    std::min( { ts.max_tile_extent.p_min.y, sprite_offset.y, sprite_offset_retracted.y } ),
                }, {
                    std::max( ts.max_tile_extent.p_max.x,
                              sprite_width + std::max( sprite_offset.x, sprite_offset_retracted.x ) ),
                    std::max( ts.max_tile_extent.p_max.y,
                              sprite_height + std::max( sprite_offset.y, sprite_offset_retracted.y ) ),
                }
            };
            dbg( D_INFO ) << "Attempting to Load Tileset file " << tileset_image_path;
            read_image_dimensions( tileset_image_path, R, G, B );
            parse_mappings( tile_part_def );
            if( tile_part_def.has_member( "ascii" ) ) {
                load_ascii( tile_part_def );
            }
            offset += size;
            if( pump_events ) {
                inp_mngr.pump_events();
            }
        }
    } else {
        sprite_width = ts.tile_width;
        sprite_height = ts.tile_height;
        sprite_offset = point::zero;
        sprite_offset_retracted = point::zero;
        sprite_pixelscale = 1.0;
        R = -1;
        G = -1;
        B = -1;
        dbg( D_INFO ) << "Attempting to Load Tileset file " << img_path;
        read_image_dimensions( img_path, R, G, B );
        parse_mappings( config );
        offset += size;
    }

    if( config.has_array( "overlay_ordering" ) ) {
        load_overlay_ordering_into_array( config, tileset_mutation_overlay_ordering );
    }
}

#endif // defined(TILES)
