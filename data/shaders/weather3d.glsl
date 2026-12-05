#ifndef WEATHER3D_GLSL
#define WEATHER3D_GLSL

// The caller declares weather_mask_tex and mask_mapping before including this
// helper. Position is in the same center-relative scene frame as the terrain.
bool weather_roof_mask_contains( vec3 position )
{
    vec2 map_xy = position.xy + mask_mapping.xy;
    ivec2 cell = ivec2( floor( map_xy ) );
    int layers = max( 1, int( mask_mapping.w + 0.5 ) );
    int layer = int( floor( position.z / mask_mapping.z ) ) + layers / 2;
    int rows = textureSize( weather_mask_tex, 0 ).y / layers;
    return cell.x >= 0 && cell.x < textureSize( weather_mask_tex, 0 ).x &&
           cell.y >= 0 && cell.y < rows && layer >= 0 && layer < layers;
}

float weather_roof_exposure( vec3 position )
{
    if( !weather_roof_mask_contains( position ) ) {
        // Precipitation remains dry outside its local mask. Bounce receivers
        // must additionally check weather_roof_mask_contains and fail closed.
        return 0.0;
    }
    vec2 map_xy = position.xy + mask_mapping.xy;
    ivec2 cell = ivec2( floor( map_xy ) );
    int layers = max( 1, int( mask_mapping.w + 0.5 ) );
    // A particle stays on this level until it crosses the floor above. Nearest-
    // level rounding would expose the upper half of a roofed interior.
    int layer = int( floor( position.z / mask_mapping.z ) ) + layers / 2;
    int rows = textureSize( weather_mask_tex, 0 ).y / layers;
    return texelFetch( weather_mask_tex, ivec2( cell.x, layer * rows + cell.y ), 0 ).r;
}

#endif
