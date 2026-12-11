#pragma once
#ifndef CATA_SRC_SPRITE_GEOMETRY_H
#define CATA_SRC_SPRITE_GEOMETRY_H

#include <algorithm>
#include <cmath>
#include <optional>

#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_compiler_support.h"
#include "domains/systems/math_defines.h"

// Screen/source pixel coordinates, independent of a graphics backend.
struct sprite_rectangle {
    point origin;
    point size;
};

// Capture these values after sprite/lighting selection, on the renderer owner.
// No map, texture, renderer, or scratch-buffer references escape into this input.
struct sprite_geometry_input {
    point screen_position;
    point sprite_size;
    point screen_tile_size;
    point tileset_tile_size;
    point offset;
    point offset_retracted;
    point extra_offset;
    int stacked_height = 0;
    int retract = 0;
    float pixelscale = 1.0f;
    bool rotate_sprite = false;
    int rotation = 0;
    bool isometric = false;
    bool allow_diagonal_rotation = false;
    bool calculate_opaque_bounds = false;
    sprite_rectangle source_opaque_bounds;
    std::optional<double> exact_angle_deg;
    float scale_x = 1.0f;
    float scale_y = 1.0f;
    bool anchor_to_tile_center = false;
};

struct sprite_geometry_result {
    // Before backend-specific submission adjustments; tint replay uses this rect.
    sprite_rectangle destination;
    std::optional<sprite_rectangle> opaque_bounds;
    double angle = 0;
    bool flip_horizontal = false;
    bool flip_vertical = false;
    // Retained even for isometric sprites: legacy Direct3D adjusts cases 1 and 3.
    int rotation_code = 0;
};

// Pure preparation. Positive sprite and tile dimensions come from the loaded
// tileset. Inputs and returned values can be owned by a job; SDL submission,
// tint scratch, and the ordered per-tile height accumulator stay with the caller.
CATA_FORCEINLINE sprite_geometry_result prepare_sprite_geometry( const sprite_geometry_input
        &input )
{
    sprite_geometry_result result;
    const point tile_offset = input.retract <= 0 ? input.offset :
                              input.retract >= 100 ? input.offset_retracted :
                              input.offset + ( input.offset_retracted - input.offset ) * input.retract / 100;
    const point unscaled_origin = input.screen_position + point(
                                      divide_round_down( ( tile_offset.x + input.extra_offset.x ) * input.screen_tile_size.x,
                                              input.tileset_tile_size.x ),
                                      divide_round_down( ( tile_offset.y + input.extra_offset.y - input.stacked_height ) *
                                              input.screen_tile_size.x, input.tileset_tile_size.x ) );
    const point raw_size(
        input.sprite_size.x * input.screen_tile_size.x * input.pixelscale / input.tileset_tile_size.x,
        input.sprite_size.y * input.screen_tile_size.y * input.pixelscale / input.tileset_tile_size.y );
    const int scaled_w = input.scale_x == 1.0f
                         ? raw_size.x
                         : std::max( 1, static_cast<int>( raw_size.x * input.scale_x + 0.5f ) );
    const int scaled_h = input.scale_y == 1.0f
                         ? raw_size.y
                         : std::max( 1, static_cast<int>( raw_size.y * input.scale_y + 0.5f ) );
    result.destination.origin = unscaled_origin + point( ( raw_size.x - scaled_w ) / 2,
                                ( raw_size.y - scaled_h ) / 2 );
    result.destination.size = point( scaled_w, scaled_h );

    if( input.rotate_sprite ) {
        if( input.exact_angle_deg ) {
            result.angle = *input.exact_angle_deg;
        } else {
            result.rotation_code = input.rotation == -1 ? -1 :
                                   input.allow_diagonal_rotation ? input.rotation : input.rotation % 4;
            if( input.rotation == -1 ) {
                result.flip_horizontal = true;
            } else if( !input.isometric ) {
                switch( result.rotation_code ) {
                    case 1:
                        result.angle = 90;
                        break;
                    case 2:
                        result.flip_horizontal = true;
                        result.flip_vertical = true;
                        break;
                    case 3:
                        result.angle = -90;
                        break;
                    case 5:
                        result.angle = 45;
                        break;
                    case 6:
                        result.angle = -45;
                        break;
                    case 7:
                        result.angle = -135;
                        break;
                    case 8:
                        result.angle = 135;
                        break;
                    default:
                        break;
                }
            }
        }
    }

    if( input.anchor_to_tile_center && !input.isometric ) {
        // Oversized vehicle art must keep its ground anchor through scale and rotation.
        const double anchor_x = input.screen_position.x + input.screen_tile_size.x / 2.0 +
                                static_cast<double>( input.extra_offset.x ) * input.screen_tile_size.x /
                                input.tileset_tile_size.x;
        const double anchor_y = input.screen_position.y + input.screen_tile_size.y / 2.0 +
                                static_cast<double>( input.extra_offset.y - input.stacked_height ) *
                                input.screen_tile_size.x / input.tileset_tile_size.x;
        const double center_x = ( unscaled_origin.x + raw_size.x / 2.0 - anchor_x ) * input.scale_x;
        const double center_y = ( unscaled_origin.y + raw_size.y / 2.0 - anchor_y ) * input.scale_y;
        const double radians = result.angle * M_PI / 180.0;
        const double cosine = std::cos( radians );
        const double sine = std::sin( radians );
        result.destination.origin = point(
                                        static_cast<int>( std::lround( anchor_x + center_x * cosine - center_y * sine - scaled_w / 2.0 ) ),
                                        static_cast<int>( std::lround( anchor_y + center_x * sine + center_y * cosine - scaled_h /
                                                2.0 ) ) );
    }

    if( input.calculate_opaque_bounds && input.source_opaque_bounds.size.x > 0 &&
        input.source_opaque_bounds.size.y > 0 ) {
        sprite_rectangle opaque = input.source_opaque_bounds;
        // Preserve the existing tint footprint, including its modulo-4 folding
        // for diagonal bullets. Quarter-turn bounds were not rotated here.
        if( input.rotate_sprite ) {
            if( input.rotation == -1 || ( !input.isometric && input.rotation % 4 == 2 ) ) {
                opaque.origin.x = input.sprite_size.x - opaque.origin.x - opaque.size.x;
            }
            if( !input.isometric && input.rotation % 4 == 2 ) {
                opaque.origin.y = input.sprite_size.y - opaque.origin.y - opaque.size.y;
            }
        }
        result.opaque_bounds = sprite_rectangle {
            result.destination.origin + point(
            opaque.origin.x *result.destination.size.x / input.sprite_size.x,
            opaque.origin.y *result.destination.size.y / input.sprite_size.y ),
            point( opaque.size.x *result.destination.size.x / input.sprite_size.x,
            opaque.size.y *result.destination.size.y / input.sprite_size.y )
        };
    }
    return result;
}

#endif // CATA_SRC_SPRITE_GEOMETRY_H
