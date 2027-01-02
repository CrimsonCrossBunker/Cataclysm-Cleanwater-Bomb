#if defined(TILES)
#include "legacy_frontends/sdl/tileset_loader.h"

#include <array>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/options.h"
#include "domains/systems/overlay_ordering.h"
#include "domains/worldgen/mod_tileset.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/point.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/sdl/smooth_lighting.h"

#define dbg(x) DebugLog((x),D_SDL) << __FILE__ << ":" << __LINE__ << ": "

namespace
{

std::optional<int> offset_mask_fg( const std::optional<int> &raw_mask, const int sprite_id_offset )
{
    if( !raw_mask || *raw_mask < 0 ) {
        return std::nullopt;
    }
    const int shifted = *raw_mask + sprite_id_offset;
    return shifted >= 0 ? std::optional<int>( shifted ) : std::nullopt;
}

std::optional<int> read_json_mask_fg( const JsonObject &obj, const int sprite_id_offset )
{
    if( !obj.has_int( "mask_fg" ) ) {
        return std::nullopt;
    }
    const int raw = obj.get_int( "mask_fg" );
    if( raw < 0 ) {
        return std::nullopt;
    }
    const int shifted = raw + sprite_id_offset;
    return shifted >= 0 ? std::optional<int>( shifted ) : std::nullopt;
}

std::optional<std::array<int, 4>> read_json_nine_slice( const JsonObject &obj )
{
    if( !obj.has_array( "nine_slice" ) ) {
        return std::nullopt;
    }
    std::array<int, 4> res{};
    JsonArray arr = obj.get_array( "nine_slice" );
    if( arr.size() != 4 ) {
        obj.throw_error_at( "nine_slice", "nine_slice must contain exactly 4 integers" );
    }
    for( size_t i = 0; i < 4; ++i ) {
        res[i] = arr.get_int( i );
    }
    return res;
}

template<typename LoadNativeTileFn>
void populate_native_subtiles( const mod_tileset_tile_definition &entry, const std::string &id,
                               tile_type &tile, const point &sprite_offset,
                               const point &sprite_offset_retracted, const float sprite_pixelscale,
                               const int atlas_spec_version, const int sprite_id_offset,
                               LoadNativeTileFn &&load_native_tile_fn )
{
    const std::optional<int> parent_mask_fg = offset_mask_fg( entry.mask_fg, sprite_id_offset );
    for( const mod_tileset_tile_definition &subentry : entry.additional_tiles ) {
        for( const std::string &subtile_id : subentry.ids ) {
            std::string id_with_parent = id;
            id_with_parent += "_";
            id_with_parent += subtile_id;
            tile_type &subtile = load_native_tile_fn( subentry, id_with_parent );
            subtile.offset = sprite_offset;
            subtile.offset_retracted = sprite_offset_retracted;
            subtile.pixelscale = sprite_pixelscale;
            subtile.rotates = subentry.rotates.value_or( true );
            subtile.subtile_scale = subentry.subtile_scale.value_or(
                                        entry.subtile_scale.value_or( true ) );
            subtile.vehicle_z_order = subentry.vehicle_z_order.has_value()
                                      ? subentry.vehicle_z_order : entry.vehicle_z_order;
            subtile.spec_version = atlas_spec_version;
            subtile.mask_fg = subentry.mask_fg.has_value()
                              ? offset_mask_fg( subentry.mask_fg, sprite_id_offset )
                              : parent_mask_fg;
            subtile.nine_slice = subentry.nine_slice.has_value()
                                 ? subentry.nine_slice : entry.nine_slice;
            subtile.height_3d = entry.height_3d;
            subtile.animated = subentry.animated;
            tile.available_subtiles.push_back( subtile_id );
        }
    }
}

template<typename LoadTileFn>
void populate_mapping_subtiles( const JsonObject &entry, const std::string &t_id,
                                tile_type &curr_tile, const point &sprite_offset,
                                const point &sprite_offset_retracted, const float sprite_pixelscale,
                                const bool t_subtile_scale,
                                const std::optional<int> &t_vehicle_z_order,
                                const int atlas_spec_version, const int sprite_id_offset,
                                const std::optional<int> &t_mask_fg,
                                const std::optional<std::array<int, 4>> &t_nine_slice,
                                const int t_h3d,
                                LoadTileFn &&load_tile_fn )
{
    for( const JsonObject subentry : entry.get_array( "additional_tiles" ) ) {
        const std::string s_id = subentry.get_string( "id" );
        const std::string m_id = str_cat( t_id, "_", s_id );
        tile_type &curr_subtile = load_tile_fn( subentry, m_id );
        // a subtile takes its entry's anchor unless it names its own
        curr_subtile.light_anchor = smooth_lighting::read_light_anchor(
                                        subentry.has_member( "light_anchor" ) ? subentry : entry );
        curr_subtile.offset = sprite_offset;
        curr_subtile.offset_retracted = sprite_offset_retracted;
        curr_subtile.pixelscale = sprite_pixelscale;
        curr_subtile.rotates = subentry.get_bool( "rotates", true );
        curr_subtile.subtile_scale = subentry.get_bool( "subtile_scale", t_subtile_scale );
        curr_subtile.vehicle_z_order = subentry.has_member( "vehicle_z_order" ) ?
                                       std::optional<int>( subentry.get_int( "vehicle_z_order" ) ) : t_vehicle_z_order;
        curr_subtile.spec_version = atlas_spec_version;
        curr_subtile.mask_fg = subentry.has_member( "mask_fg" ) ?
                               read_json_mask_fg( subentry, sprite_id_offset ) : t_mask_fg;
        curr_subtile.nine_slice = subentry.has_member( "nine_slice" ) ?
                                  read_json_nine_slice( subentry ) : t_nine_slice;
        curr_subtile.height_3d = t_h3d;
        curr_subtile.animated = subentry.get_bool( "animated", false );
        curr_tile.available_subtiles.push_back( s_id );
    }
}

void parse_sprite_variation_objects( const JsonArray &g_array, std::string_view objname,
                                     const int sprite_id_offset,
                                     weighted_int_list<std::vector<int>> &vs )
{
    for( const JsonObject vo : g_array ) {
        std::vector<int> v;
        const int weight = vo.get_int( "weight" );
        // negative weight is invalid
        if( weight < 0 ) {
            vo.throw_error_at( objname, "Invalid weight for sprite variation (<0)" );
        }
        // int sprite means one sprite
        if( vo.has_int( "sprite" ) ) {
            const int sprite_id = vo.get_int( "sprite" ) + sprite_id_offset;
            if( sprite_id >= 0 ) {
                v.push_back( sprite_id );
            }
        } else if( vo.has_array( "sprite" ) ) {
            // array sprite means rotations
            for( const int spr : vo.get_array( "sprite" ) ) {
                const int sprite_id = spr + sprite_id_offset;
                if( sprite_id >= 0 ) {
                    v.push_back( sprite_id );
                }
            }
        }
        if( v.size() != 1 && v.size() != 2 && v.size() != 4 ) {
            vo.throw_error_at( objname, "Invalid number of sprites (not 1, 2, or 4)" );
        }
        vs.add( v, weight );
    }
}

} // namespace

void tileset_cache::loader::load_native_sprite_variations(
    const std::vector<mod_tileset_sprite_variation> &source,
    weighted_int_list<std::vector<int>> &target ) const
{
    for( const mod_tileset_sprite_variation &variation : source ) {
        std::vector<int> sprites;
        sprites.reserve( variation.sprites.size() );
        for( const int sprite : variation.sprites ) {
            const int sprite_id = sprite + sprite_id_offset;
            if( sprite_id >= 0 ) {
                sprites.push_back( sprite_id );
            }
        }
        target.add( sprites, variation.weight );
    }
}

tile_type &tileset_cache::loader::load_native_tile(
    const mod_tileset_tile_definition &entry, const std::string &id )
{
    if( ts.find_tile_type( id ) ) {
        ts.duplicate_ids.insert( id );
    }
    tile_type tile;
    load_native_sprite_variations( entry.foreground, tile.fg );
    load_native_sprite_variations( entry.background, tile.bg );
    return ts.create_tile_type( id, std::move( tile ) );
}

void tileset_cache::loader::parse_native_mappings(
    const mod_tileset_atlas_definition &atlas )
{
    const auto load_fn = [this]( const mod_tileset_tile_definition & def,
    const std::string & tid ) -> tile_type & {
        return load_native_tile( def, tid );
    };
    for( const mod_tileset_tile_definition &entry : atlas.tiles ) {
        for( const std::string &id : entry.ids ) {
            tile_type &tile = load_native_tile( entry, id );
            tile.offset = sprite_offset;
            tile.offset_retracted = sprite_offset_retracted;
            tile.pixelscale = sprite_pixelscale;
            if( entry.multitile ) {
                populate_native_subtiles( entry, id, tile, sprite_offset,
                                          sprite_offset_retracted, sprite_pixelscale,
                                          atlas.spec_version, sprite_id_offset, load_fn );
            }
            tile.multitile = entry.multitile;
            tile.rotates = entry.rotates.value_or( entry.multitile );
            tile.subtile_scale = entry.subtile_scale.value_or( true );
            tile.vehicle_z_order = entry.vehicle_z_order;
            tile.spec_version = atlas.spec_version;
            tile.mask_fg = offset_mask_fg( entry.mask_fg, sprite_id_offset );
            tile.nine_slice = entry.nine_slice;
            tile.height_3d = entry.height_3d;
            tile.animated = entry.animated;
        }
    }
    dbg( D_INFO ) << "Tile Width: " << ts.tile_width << " Tile Height: " << ts.tile_height <<
                  " Tile Definitions: " << ts.tile_ids.size();
}

void tileset_cache::loader::parse_native_atlases(
    const mod_tileset_definition &definition,
    const cata_path &tileset_root, const bool pump_events )
{
    for( const mod_tileset_atlas_definition &atlas : definition.atlases ) {
        const cata_path image_path = tileset_root / atlas.file;
        R = atlas.transparency_r;
        G = atlas.transparency_g;
        B = atlas.transparency_b;
        sprite_width = atlas.sprite_width > 0 ? atlas.sprite_width : ts.tile_width;
        sprite_height = atlas.sprite_height > 0 ? atlas.sprite_height : ts.tile_height;
        sprite_offset = point( atlas.sprite_offset_x, atlas.sprite_offset_y );
        sprite_offset_retracted = point(
                                      atlas.sprite_offset_x_retracted,
                                      atlas.sprite_offset_y_retracted );
        sprite_pixelscale = atlas.pixelscale;
        ts.max_tile_extent = half_open_rectangle<point> {
            {
                std::min( {
                    ts.max_tile_extent.p_min.x, sprite_offset.x,
                    sprite_offset_retracted.x } ),
                std::min( {
                    ts.max_tile_extent.p_min.y, sprite_offset.y,
                    sprite_offset_retracted.y } ),
            }, {
                std::max( ts.max_tile_extent.p_max.x,
                          sprite_width + std::max( sprite_offset.x,
                                                   sprite_offset_retracted.x ) ),
                std::max( ts.max_tile_extent.p_max.y,
                          sprite_height + std::max( sprite_offset.y,
                                                    sprite_offset_retracted.y ) ),
            }
        };
        dbg( D_INFO ) << "Attempting to Load Lua-first Mod tileset file " << image_path;
        read_image_dimensions( image_path, R, G, B );
        parse_native_mappings( atlas );
        for( const mod_tileset_ascii_definition &entry : atlas.ascii ) {
            load_native_ascii_set( entry );
        }
        if( !atlas.state_modifiers.empty() ) {
            load_native_state_modifiers( atlas, image_path );
        }
        if( !atlas.global_warp_whitelist.empty() ) {
            ts.global_warp_whitelist = atlas.global_warp_whitelist;
        }
        if( !atlas.global_warp_blacklist.empty() ) {
            ts.global_warp_blacklist = atlas.global_warp_blacklist;
        }
        offset += size;
        if( pump_events ) {
            inp_mngr.pump_events();
        }
    }
    for( const mod_tileset_overlay_ordering &ordering :
         definition.overlay_ordering ) {
        for( const std::string &id : ordering.ids ) {
            tileset_mutation_overlay_ordering[id] = ordering.order;
        }
    }
}

void tileset_cache::loader::parse_mappings( const JsonObject &config )
{
    const int atlas_spec_version = config.get_int( "spec_version", 1 );
    if( !config.has_member( "tiles" ) ) {
        if( atlas_spec_version >= 2 ) {
            return;
        }
        config.throw_error( "\"tiles\" section missing" );
    }
    const auto load_fn = [this]( const JsonObject & obj, const std::string & sid ) -> tile_type & {
        return load_tile( obj, sid );
    };

    for( const JsonObject entry : config.get_array( "tiles" ) ) {
        std::vector<std::string> ids;
        if( entry.has_string( "id" ) ) {
            ids.push_back( entry.get_string( "id" ) );
        } else if( entry.has_array( "id" ) ) {
            ids = entry.get_string_array( "id" );
        }
        for( const std::string &t_id : ids ) {
            tile_type &curr_tile = load_tile( entry, t_id );
            curr_tile.light_anchor = smooth_lighting::read_light_anchor( entry );
            curr_tile.offset = sprite_offset;
            curr_tile.offset_retracted = sprite_offset_retracted;
            curr_tile.pixelscale = sprite_pixelscale;
            const bool t_multi = entry.get_bool( "multitile", false );
            const bool t_rota = entry.get_bool( "rotates", t_multi );
            const bool t_subtile_scale = entry.get_bool( "subtile_scale", true );
            std::optional<int> t_vehicle_z_order;
            if( entry.has_member( "vehicle_z_order" ) ) {
                t_vehicle_z_order = entry.get_int( "vehicle_z_order" );
            }
            const std::optional<int> t_mask_fg = read_json_mask_fg( entry, sprite_id_offset );
            const std::optional<std::array<int, 4>> t_nine_slice = read_json_nine_slice( entry );
            const int t_h3d = entry.get_int( "height_3d", 0 );
            if( t_multi ) {
                populate_mapping_subtiles( entry, t_id, curr_tile, sprite_offset,
                                           sprite_offset_retracted, sprite_pixelscale,
                                           t_subtile_scale, t_vehicle_z_order,
                                           atlas_spec_version, sprite_id_offset,
                                           t_mask_fg, t_nine_slice, t_h3d, load_fn );
            } else if( entry.has_array( "additional_tiles" ) ) {
                try {
                    entry.throw_error( "Additional tiles defined, but 'multitile' is not true." );
                } catch( const JsonError &err ) {
                    debugmsg( "(json-error)\n%s", err.what() );
                }
            }
            // write the information of the base tile to curr_tile
            curr_tile.multitile = t_multi;
            curr_tile.rotates = t_rota;
            curr_tile.subtile_scale = t_subtile_scale;
            curr_tile.vehicle_z_order = t_vehicle_z_order;
            curr_tile.spec_version = atlas_spec_version;
            curr_tile.mask_fg = t_mask_fg;
            curr_tile.nine_slice = t_nine_slice;
            curr_tile.height_3d = t_h3d;
            curr_tile.animated = entry.get_bool( "animated", false );
        }
    }
    dbg( D_INFO ) << "Tile Width: " << ts.tile_width << " Tile Height: " << ts.tile_height <<
                  " Tile Definitions: " << ts.tile_ids.size();
}

tile_type &tileset_cache::loader::load_tile( const JsonObject &entry, const std::string &id )
{
    if( ts.find_tile_type( id ) ) {
        ts.duplicate_ids.insert( id );
    }
    tile_type curr_subtile;

    load_tile_spritelists( entry, curr_subtile.fg, "fg" );
    load_tile_spritelists( entry, curr_subtile.bg, "bg" );

    return ts.create_tile_type( id, std::move( curr_subtile ) );
}

void tileset_cache::loader::load_tile_spritelists( const JsonObject &entry,
        weighted_int_list<std::vector<int>> &vs,
        std::string_view objname ) const
{
    // json array indicates rotations or variations
    if( entry.has_array( objname ) ) {
        JsonArray g_array = entry.get_array( objname );
        // int elements of array indicates rotations
        // create one variation, populate sprite_ids with list of ints
        if( g_array.test_int() ) {
            std::vector<int> v;
            for( const int spr : g_array ) {
                const int sprite_id = spr + sprite_id_offset;
                if( sprite_id >= 0 ) {
                    v.push_back( sprite_id );
                }
            }
            vs.add( v, 1 );
        } else if( g_array.test_object() ) {
            // object elements of array indicates variations
            parse_sprite_variation_objects( g_array, objname, sprite_id_offset, vs );
        }
    } else if( entry.has_int( objname ) && entry.get_int( objname ) >= 0 ) {
        // json int indicates a single sprite id
        vs.add( std::vector<int>( {entry.get_int( objname ) + sprite_id_offset} ), 1 );
    }
}

#endif // defined(TILES)
