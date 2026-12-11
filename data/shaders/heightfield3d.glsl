#ifndef HEIGHTFIELD3D_GLSL
#define HEIGHTFIELD3D_GLSL

// The caller declares height_tex, grid_material_tex and height_mapping. World XY
// and the mapping origin are view-center-relative; texels store display-unit
// height offsets. Material texel 3 holds a per-tile display-height override:
// y = 0 natural corners, 1 flat platform, 2 interpolated transport surface;
// texel 4 holds water depth at the tile centre.
float terrain_raw_height_at( vec2 world_xy )
{
    vec2 p = world_xy - height_mapping.xy;
    ivec2 size = textureSize( height_tex, 0 );
    vec2 clamped = clamp( p, vec2( 0.0 ), vec2( size - 1 ) );
    ivec2 base = ivec2( floor( clamped ) );
    vec2 f = clamped - floor( clamped );
    // Grid vertices and their four normal taps land exactly on height texels.
    if( f.x == 0.0 && f.y == 0.0 ) {
        return texelFetch( height_tex, base, 0 ).r;
    }
    ivec2 next = min( base + ivec2( 1 ), size - 1 );
    float top = mix( texelFetch( height_tex, base, 0 ).r,
                     texelFetch( height_tex, ivec2( next.x, base.y ), 0 ).r, f.x );
    float bottom = mix( texelFetch( height_tex, ivec2( base.x, next.y ), 0 ).r,
                        texelFetch( height_tex, next, 0 ).r, f.x );
    return mix( top, bottom, f.y );
}

vec4 terrain_tile_display( ivec2 tile )
{
    ivec2 size = textureSize( height_tex, 0 );
    if( textureSize( grid_material_tex, 0 ).x != size.x * 5 ) {
        return vec4( 0.0 );
    }
    tile = clamp( tile, ivec2( 0 ), size - 2 );
    vec4 display = texelFetch( grid_material_tex, ivec2( tile.x * 5 + 3, tile.y ), 0 );
    // Uploads cover only the cells whose bytes changed. A cleared occupancy
    // flag marks the cells this gather did not visit, so stale metadata
    // elsewhere in the persistent texture is ignored.
    return display.z > 0.5 ? display : vec4( 0.0 );
}

vec4 terrain_tile_display_at( vec2 world_xy )
{
    return terrain_tile_display( ivec2( floor( world_xy - height_mapping.xy ) ) );
}

float terrain_tile_center_height( ivec2 tile )
{
    ivec2 size = textureSize( height_tex, 0 );
    tile = clamp( tile, ivec2( 0 ), size - 2 );
    vec4 display = terrain_tile_display( tile );
    if( display.z > 0.5 && display.y > 0.5 ) {
        return display.x;
    }
    return terrain_raw_height_at( vec2( tile ) + height_mapping.xy + 0.5 );
}

float terrain_transport_height_at( vec2 world_xy )
{
    // Transport elevations live at tile centres. Every shared edge therefore
    // receives the same interpolated height from either adjoining road tile.
    vec2 p = world_xy - height_mapping.xy - 0.5;
    ivec2 base = ivec2( floor( p ) );
    vec2 f = fract( p );
    float top = mix( terrain_tile_center_height( base ),
                     terrain_tile_center_height( base + ivec2( 1, 0 ) ), f.x );
    float bottom = mix( terrain_tile_center_height( base + ivec2( 0, 1 ) ),
                        terrain_tile_center_height( base + ivec2( 1, 1 ) ), f.x );
    return mix( top, bottom, f.y );
}

float terrain_tile_corner_height( ivec2 tile, vec2 world_xy )
{
    ivec2 size = textureSize( height_tex, 0 );
    if( any( lessThan( tile, ivec2( 0 ) ) ) || any( greaterThanEqual( tile, size - 1 ) ) ) {
        return terrain_raw_height_at( world_xy );
    }
    vec4 display = terrain_tile_display( tile );
    if( display.z > 0.5 && display.y > 1.5 ) {
        return terrain_transport_height_at( world_xy );
    }
    if( display.z > 0.5 && display.y > 0.5 ) {
        return display.x;
    }
    return terrain_raw_height_at( world_xy );
}

float terrain_height_at( vec2 world_xy )
{
    return terrain_tile_corner_height(
               ivec2( floor( world_xy - height_mapping.xy ) ), world_xy );
}

float terrain_tile_water_depth( ivec2 tile )
{
    if( terrain_tile_display( tile ).z < 0.5 ) {
        return 0.0;
    }
    ivec2 size = textureSize( height_tex, 0 );
    tile = clamp( tile, ivec2( 0 ), size - 2 );
    return max( texelFetch( grid_material_tex, ivec2( tile.x * 5 + 4, tile.y ), 0 ).x, 0.0 );
}

float terrain_water_depth_at( vec2 world_xy )
{
    // Water depth lives at tile centres, unlike the corner-based terrain height.
    // Bilinear centre sampling gives every shared edge the same depth on both sides.
    vec2 p = world_xy - height_mapping.xy - 0.5;
    ivec2 base = ivec2( floor( p ) );
    vec2 f = fract( p );
    float top = mix( terrain_tile_water_depth( base ),
                     terrain_tile_water_depth( base + ivec2( 1, 0 ) ), f.x );
    float bottom = mix( terrain_tile_water_depth( base + ivec2( 0, 1 ) ),
                        terrain_tile_water_depth( base + ivec2( 1, 1 ) ), f.x );
    return mix( top, bottom, f.y );
}

float terrain_bed_corner_height( ivec2 tile, vec2 world_xy )
{
    return terrain_tile_corner_height( tile, world_xy ) - terrain_water_depth_at( world_xy );
}

float terrain_bed_height_at( vec2 world_xy )
{
    return terrain_height_at( world_xy ) - terrain_water_depth_at( world_xy );
}

vec3 terrain_tile_normal( ivec2 tile, vec2 world_xy )
{
    vec4 display = terrain_tile_display( tile );
    if( display.z > 0.5 && display.y > 1.5 ) {
        float dx = ( terrain_transport_height_at( world_xy + vec2( 1.0, 0.0 ) ) -
                     terrain_transport_height_at( world_xy - vec2( 1.0, 0.0 ) ) ) * 0.5;
        float dy = ( terrain_transport_height_at( world_xy + vec2( 0.0, 1.0 ) ) -
                     terrain_transport_height_at( world_xy - vec2( 0.0, 1.0 ) ) ) * 0.5;
        return normalize( vec3( -dx, -dy, 1.0 ) );
    }
    if( display.z > 0.5 && display.y > 0.5 ) {
        return vec3( 0.0, 0.0, 1.0 );
    }
    float dx = ( terrain_raw_height_at( world_xy + vec2( 1.0, 0.0 ) ) -
                 terrain_raw_height_at( world_xy - vec2( 1.0, 0.0 ) ) ) * 0.5;
    float dy = ( terrain_raw_height_at( world_xy + vec2( 0.0, 1.0 ) ) -
                 terrain_raw_height_at( world_xy - vec2( 0.0, 1.0 ) ) ) * 0.5;
    return normalize( vec3( -dx, -dy, 1.0 ) );
}

vec3 terrain_height_normal( vec2 world_xy )
{
    return terrain_tile_normal( ivec2( floor( world_xy - height_mapping.xy ) ), world_xy );
}

vec3 terrain_bed_normal( ivec2 tile, vec2 world_xy )
{
    vec3 surface = terrain_tile_normal( tile, world_xy );
    float depth_dx = ( terrain_water_depth_at( world_xy + vec2( 1.0, 0.0 ) ) -
                       terrain_water_depth_at( world_xy - vec2( 1.0, 0.0 ) ) ) * 0.5;
    float depth_dy = ( terrain_water_depth_at( world_xy + vec2( 0.0, 1.0 ) ) -
                       terrain_water_depth_at( world_xy - vec2( 0.0, 1.0 ) ) ) * 0.5;
    vec2 surface_slope = -surface.xy / max( surface.z, 0.001 );
    return normalize( vec3( -( surface_slope - vec2( depth_dx, depth_dy ) ), 1.0 ) );
}

#endif
