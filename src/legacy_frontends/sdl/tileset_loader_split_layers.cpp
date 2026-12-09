#if defined(TILES)
#include "legacy_frontends/sdl/tileset_loader.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/output_text.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/mod_tileset.h"
#include "legacy_frontends/curses/cursesdef.h"

namespace
{

std::string get_ascii_tile_id( const uint32_t sym, const int FG, const int BG )
{
    return std::string( { 'A', 'S', 'C', 'I', 'I', '_', static_cast<char>( sym ),
                          static_cast<char>( FG ), static_cast<char>( BG )
                        } );
}

std::string read_layer_context( const JsonObject &item )
{
    std::string context;
    if( item.has_string( "context" ) ) {
        context = item.get_string( "context" );
        const furn_str_id furn_exists( context );
        const ter_str_id ter_exists( context );
        if( !furn_exists.is_valid() && !ter_exists.is_valid() ) {
            debugmsg( "Layering data: %s not a valid furniture/terrain object", context );
        }
    } else if( item.has_array( "context" ) ) {
        //currently, only one flag can be defined, and must be in an array
        context = item.get_array( "context" ).next_value().get_string();
    }
    return context;
}

std::vector<layer_context_sprites> parse_item_layer_variants(
    const JsonObject &config, const JsonObject &item, const std::string &append_suffix )
{
    std::vector<layer_context_sprites> item_layers;
    for( const JsonObject vars : item.get_array( "item_variants" ) ) {
        if( !vars.has_member( "item" ) || !vars.has_member( "layer" ) ) {
            config.throw_error( "items configured incorrectly" );
        }
        layer_context_sprites lcs;
        lcs.id = vars.get_string( "item" );
        lcs.layer = vars.get_int( "layer" );
        point off;
        if( vars.has_member( "offset_x" ) ) {
            off.x = vars.get_int( "offset_x" );
        }
        if( vars.has_member( "offset_y" ) ) {
            off.y = vars.get_int( "offset_y" );
        }
        lcs.offset = off;
        lcs.append_suffix = append_suffix;
        int total_weight = 0;
        if( vars.has_array( "sprite" ) ) {
            for( const JsonObject sprites : vars.get_array( "sprite" ) ) {
                const std::string id = sprites.get_string( "id" );
                const int weight = sprites.get_int( "weight", 1 );
                lcs.sprite.emplace( id, weight );
                total_weight += weight;
            }
        } else {
            //default if unprovided = item name
            lcs.sprite.emplace( lcs.id, 1 );
            total_weight = 1;
        }
        lcs.total_weight = total_weight;
        item_layers.push_back( lcs );
    }
    // sort them based on layering so we can draw them correctly
    std::sort( item_layers.begin(), item_layers.end(),
    []( const layer_context_sprites & a, const layer_context_sprites & b ) {
        return a.layer < b.layer;
    } );
    return item_layers;
}

std::vector<layer_context_sprites> parse_field_layer_variants(
    const JsonObject &config, const JsonObject &item )
{
    std::vector<layer_context_sprites> field_layers;
    for( const JsonObject vars : item.get_array( "field_variants" ) ) {
        if( !vars.has_member( "field" ) || !vars.has_array( "sprite" ) ) {
            config.throw_error( "fields configured incorrectly" );
        }
        layer_context_sprites lcs;
        lcs.id = vars.get_string( "field" );
        point off;
        if( vars.has_member( "offset_x" ) ) {
            off.x = vars.get_int( "offset_x" );
        }
        if( vars.has_member( "offset_y" ) ) {
            off.y = vars.get_int( "offset_y" );
        }
        lcs.offset = off;
        int total_weight = 0;
        for( const JsonObject sprites : vars.get_array( "sprite" ) ) {
            const std::string id = sprites.get_string( "id" );
            const int weight = sprites.get_int( "weight", 1 );
            lcs.sprite.emplace( id, weight );
            total_weight += weight;
        }
        lcs.total_weight = total_weight;
        field_layers.push_back( lcs );
    }
    return field_layers;
}

} // namespace

void tileset_cache::loader::load_layers( const JsonObject &config )
{
    for( const JsonObject item : config.get_array( "variants" ) ) {
        if( !item.has_member( "context" ) ||
            ( !item.has_array( "item_variants" ) && !item.has_array( "field_variants" ) ) ) {
            config.throw_error( "layering configured incorrectly" );
        }
        const std::string context = read_layer_context( item );
        std::string append_suffix;
        if( item.has_string( "append_variants" ) ) {
            append_suffix = item.get_string( "append_variants" );
            if( append_suffix.empty() ) {
                config.throw_error( "append_variants cannot be empty string" );
            }
        }
        if( item.has_array( "item_variants" ) ) {
            ts.item_layer_data.emplace(
                context, parse_item_layer_variants( config, item, append_suffix ) );
        }
        if( item.has_array( "field_variants" ) ) {
            ts.field_layer_data.emplace(
                context, parse_field_layer_variants( config, item ) );
        }
    }
}

void tileset_cache::loader::process_variations_after_loading(
    weighted_int_list<std::vector<int>> &vs ) const
{
    // loop through all of the variations
    for( auto &v : vs ) {
        // in a given variation, erase any invalid sprite ids
        v.first.erase(
            std::remove_if(
                v.first.begin(),
                v.first.end(),
        [&]( int id ) {
            return id >= offset || id < 0;
        } ),
        v.first.end()
        );
    }
    // erase any variations with no valid sprite ids left
    vs.erase(
        std::remove_if(
            vs.begin(),
            vs.end(),
    [&]( const std::pair<std::vector<int>, int> &o ) {
        return o.first.empty();
    }
        ),
    vs.end()
    );
    // populate the bookkeeping table used for selecting sprite variations
    vs.precalc();
}

void tileset_cache::loader::add_ascii_subtile( tile_type &curr_tile, const std::string &t_id,
        int sprite_id, const std::string &s_id )
{
    const std::string m_id = t_id + "_" + s_id;
    tile_type curr_subtile;
    curr_subtile.fg.add( std::vector<int>( {sprite_id} ), 1 );
    curr_subtile.rotates = true;
    curr_tile.available_subtiles.push_back( s_id );
    ts.create_tile_type( m_id, std::move( curr_subtile ) );
}

void tileset_cache::loader::load_ascii( const JsonObject &config )
{
    if( !config.has_member( "ascii" ) ) {
        config.throw_error( "\"ascii\" section missing" );
    }
    for( const JsonObject entry : config.get_array( "ascii" ) ) {
        load_ascii_set( entry );
    }
}

void tileset_cache::loader::load_ascii_set( const JsonObject &entry )
{
    // tile for ASCII char 0 is at `in_image_offset`,
    // the other ASCII chars follow from there.
    const int in_image_offset = entry.get_int( "offset" );
    if( in_image_offset >= size ) {
        entry.throw_error_at( "offset", "invalid offset (out of range)" );
    }
    // color, of the ASCII char. Can be -1 to indicate all/default colors.
    int FG = -1;
    const std::string scolor = entry.get_string( "color", "DEFAULT" );
    if( scolor == "BLACK" ) {
        FG = catacurses::black;
    } else if( scolor == "RED" ) {
        FG = catacurses::red;
    } else if( scolor == "GREEN" ) {
        FG = catacurses::green;
    } else if( scolor == "YELLOW" ) {
        FG = catacurses::yellow;
    } else if( scolor == "BLUE" ) {
        FG = catacurses::blue;
    } else if( scolor == "MAGENTA" ) {
        FG = catacurses::magenta;
    } else if( scolor == "CYAN" ) {
        FG = catacurses::cyan;
    } else if( scolor == "WHITE" ) {
        FG = catacurses::white;
    } else if( scolor == "DEFAULT" ) {
        FG = -1;
    } else {
        entry.throw_error_at( "color", "invalid color for ASCII" );
    }
    // Add an offset for bold colors (ncurses has this bold attribute,
    // this mimics it). bold does not apply to default color.
    if( FG != -1 && entry.get_bool( "bold", false ) ) {
        FG += 8;
    }
    load_ascii_set( in_image_offset, FG );
}

void tileset_cache::loader::load_native_ascii_set(
    const mod_tileset_ascii_definition &entry )
{
    int foreground = -1;
    switch( entry.color ) {
        case mod_tileset_ascii_color::default_color:
            break;
        case mod_tileset_ascii_color::black:
            foreground = catacurses::black;
            break;
        case mod_tileset_ascii_color::red:
            foreground = catacurses::red;
            break;
        case mod_tileset_ascii_color::green:
            foreground = catacurses::green;
            break;
        case mod_tileset_ascii_color::yellow:
            foreground = catacurses::yellow;
            break;
        case mod_tileset_ascii_color::blue:
            foreground = catacurses::blue;
            break;
        case mod_tileset_ascii_color::magenta:
            foreground = catacurses::magenta;
            break;
        case mod_tileset_ascii_color::cyan:
            foreground = catacurses::cyan;
            break;
        case mod_tileset_ascii_color::white:
            foreground = catacurses::white;
            break;
    }
    if( foreground != -1 && entry.bold ) {
        foreground += 8;
    }
    load_ascii_set( entry.offset, foreground );
}

void tileset_cache::loader::load_ascii_set( const int in_image_offset,
        const int foreground )
{
    if( in_image_offset >= size ) {
        throw std::runtime_error( "Lua-first tileset ASCII offset is outside its atlas" );
    }
    const int base_offset = offset + in_image_offset;
    // Finally load all 256 ASCII chars (actually extended ASCII)
    for( int ascii_char = 0; ascii_char < 256; ascii_char++ ) {
        const int index_in_image = ascii_char + in_image_offset;
        if( index_in_image < 0 || index_in_image >= size ) {
            // Out of range is ignored for now.
            continue;
        }
        const std::string id = get_ascii_tile_id( ascii_char, foreground, -1 );
        tile_type curr_tile;
        curr_tile.offset = sprite_offset;
        curr_tile.offset_retracted = sprite_offset_retracted;
        curr_tile.pixelscale = sprite_pixelscale;
        auto &sprites = *curr_tile.fg.add( std::vector<int>( {index_in_image + offset} ), 1 );
        switch( ascii_char ) {
            // box bottom/top side (horizontal line)
            case LINE_OXOX_C:
                sprites[0] = 196 + base_offset;
                break;
            // box left/right side (vertical line)
            case LINE_XOXO_C:
                sprites[0] = 179 + base_offset;
                break;
            // box top left
            case LINE_OXXO_C:
                sprites[0] = 218 + base_offset;
                break;
            // box top right
            case LINE_OOXX_C:
                sprites[0] = 191 + base_offset;
                break;
            // box bottom right
            case LINE_XOOX_C:
                sprites[0] = 217 + base_offset;
                break;
            // box bottom left
            case LINE_XXOO_C:
                sprites[0] = 192 + base_offset;
                break;
            // box bottom north T (left, right, up)
            case LINE_XXOX_C:
                sprites[0] = 193 + base_offset;
                break;
            // box bottom east T (up, right, down)
            case LINE_XXXO_C:
                sprites[0] = 195 + base_offset;
                break;
            // box bottom south T (left, right, down)
            case LINE_OXXX_C:
                sprites[0] = 194 + base_offset;
                break;
            // box X (left down up right)
            case LINE_XXXX_C:
                sprites[0] = 197 + base_offset;
                break;
            // box bottom east T (left, down, up)
            case LINE_XOXX_C:
                sprites[0] = 180 + base_offset;
                break;
        }
        if( ascii_char == LINE_XOXO_C || ascii_char == LINE_OXOX_C ) {
            curr_tile.rotates = false;
            curr_tile.multitile = true;
            add_ascii_subtile( curr_tile, id, 197 + base_offset, "center" );
            add_ascii_subtile( curr_tile, id, 218 + base_offset, "corner" );
            add_ascii_subtile( curr_tile, id, 179 + base_offset, "edge" );
            add_ascii_subtile( curr_tile, id, 194 + base_offset, "t_connection" );
            add_ascii_subtile( curr_tile, id, 179 + base_offset, "end_piece" );
            add_ascii_subtile( curr_tile, id, 197 + base_offset, "unconnected" );
        }
        ts.create_tile_type( id, std::move( curr_tile ) );
    }
}

#endif // defined(TILES)
