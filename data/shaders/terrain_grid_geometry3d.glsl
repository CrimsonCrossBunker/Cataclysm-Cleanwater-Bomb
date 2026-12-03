#ifndef TERRAIN_GRID_GEOMETRY3D_GLSL
#define TERRAIN_GRID_GEOMETRY3D_GLSL

struct terrain_grid_vertex_data {
    vec3 world;
    vec2 uv;
    vec3 normal;
    float kind; // 1 = top material table, 2 = soil cliff
    float flags;
};

terrain_grid_vertex_data decode_terrain_grid_vertex( int vertex_index )
{
    const vec2 top_corners[4] = vec2[](
        vec2( 0.0, 0.0 ), vec2( 1.0, 0.0 ),
        vec2( 1.0, 1.0 ), vec2( 0.0, 1.0 ) );
    const ivec2 directions[4] = ivec2[](
        ivec2( 1, 0 ), ivec2( 0, 1 ), ivec2( -1, 0 ), ivec2( 0, -1 ) );
    const vec2 edge_corners[8] = vec2[](
        vec2( 1.0, 0.0 ), vec2( 1.0, 1.0 ),
        vec2( 1.0, 1.0 ), vec2( 0.0, 1.0 ),
        vec2( 0.0, 1.0 ), vec2( 0.0, 0.0 ),
        vec2( 0.0, 0.0 ), vec2( 1.0, 0.0 ) );

    int grid_size = textureSize( height_tex, 0 ).x;
    int top_vertex_count = grid_size * grid_size * 4;
    int cell;
    int direction = 0;
    int corner = 0;
    int end = 0;
    bool side = vertex_index >= top_vertex_count;
    bool top = true;
    if( side ) {
        int encoded = vertex_index - top_vertex_count;
        int side_index = encoded / 4;
        int vertex = encoded % 4;
        cell = side_index / 4;
        direction = side_index % 4;
        end = ( vertex == 0 || vertex == 3 ) ? 0 : 1;
        corner = direction * 2 + end;
        top = vertex < 2;
    } else {
        cell = vertex_index / 4;
        corner = vertex_index % 4;
    }

    ivec2 tile = ivec2( cell % grid_size, cell / grid_size );
    vec2 local = side ? edge_corners[corner] : top_corners[corner];
    vec2 world_xy = vec2( tile ) + height_mapping.xy + local;

    terrain_grid_vertex_data result;
    result.kind = side ? 2.0 : 1.0;
    result.flags = 0.0;
    if( !side ) {
        result.world = vec3( world_xy,
                             height_mapping.z + terrain_tile_corner_height( tile, world_xy ) );
        result.uv = local;
        result.normal = terrain_tile_normal( tile, world_xy );
        return result;
    }

    ivec2 step = directions[direction];
    result.flags = texelFetch( grid_material_tex, ivec2( tile.x * 4 + 2, tile.y ), 0 ).x;
    ivec2 neighbour_tile = tile + step;
    float top_z = terrain_tile_corner_height( tile, world_xy );
    float neighbour_z = terrain_tile_corner_height( neighbour_tile, world_xy );
    float bottom_z = min( top_z, neighbour_z );
    result.world = vec3( world_xy, height_mapping.z + ( top ? top_z : bottom_z ) );
    result.uv = vec2( float( end ), top ? 0.0 : ( top_z - bottom_z ) / max( params.y, 0.001 ) );
    vec3 outward = vec3( vec2( step ), 0.0 );
    result.normal = outward;
    return result;
}

#endif
