#include "map_internal.h"
#include "domains/character/char_movement_ops.h"

static const efftype_id effect_boomered( "boomered" );
static const field_type_str_id field_fd_clairvoyant( "fd_clairvoyant" );


void map::update_visibility_cache( const int zlev )
{
    CATA_PROFILE_SCOPE();
    Character &player_character = get_player_character();
    const tripoint_bub_ms pos = observer_position( player_character );

    const float vision_threshold = ccb::domains::character::get_vision_threshold( player_character, 
                                       get_cache_ref( pos.z() ).lm[pos.x()][pos.y()].max() );
    const int clairvoyance = ccb::domains::character::clairvoyance( player_character );
    const int unimpaired_range = player_character.unimpaired_range();
    const int light_level = static_cast<int>( g->light_level( zlev ) );
    const bool sight_impaired = ccb::domains::character::sight_impaired( player_character );
    const bool boomered = player_character.has_effect( effect_boomered );
    // Perception can change before a render-driven map-cache rebuild.
    const bool perception_changed = vision_threshold != visibility_variables_cache.vision_threshold ||
                                    clairvoyance != visibility_variables_cache.u_clairvoyance ||
                                    sight_impaired != visibility_variables_cache.u_sight_impaired ||
                                    boomered != visibility_variables_cache.u_is_boomered ||
                                    unimpaired_range != visibility_variables_cache.u_unimpaired_range ||
                                    ( zlev == visibility_variables_cache.last_zlev &&
                                      light_level != visibility_variables_cache.g_light_level );
    if( !visibility_variables_cache.visibility_cache_dirty && !perception_changed &&
        pos == visibility_variables_cache.last_pos &&
        zlev == visibility_variables_cache.last_zlev ) {
        return;
    }

    if( visibility_variables_cache.visibility_cache_dirty ||
        pos != visibility_variables_cache.last_pos || perception_changed ) {
        visibility_variables_cache.cached_levels.reset();
    }
    const bool rebuild_level = !visibility_variables_cache.cached_levels[zlev + OVERMAP_DEPTH];
    if( rebuild_level && pos.z() - zlev < observer_z_range( player_character ) &&
        zlev > -OVERMAP_DEPTH ) {
        update_visibility_cache( zlev - 1 );
    }
    // Common variables describe the requested level even when its grid is reused.
    visibility_variables_cache.variables_set = true; // Not used yet
    visibility_variables_cache.g_light_level = light_level;
    visibility_variables_cache.vision_threshold = vision_threshold;
    visibility_variables_cache.u_clairvoyance = clairvoyance;
    visibility_variables_cache.u_unimpaired_range = unimpaired_range;
    visibility_variables_cache.u_sight_impaired = sight_impaired;
    visibility_variables_cache.u_is_boomered = boomered;
    visibility_variables_cache.clairvoyance_field.reset();
    if( field_fd_clairvoyant.is_valid() ) {
        visibility_variables_cache.clairvoyance_field = field_fd_clairvoyant;
    }

    if( rebuild_level ) {
        get_cache( zlev ).visibility_generation = next_cache_generation();
        cata::mdarray<int, point_bub_sm> sm_squares_seen = {};
        // Resolve field storage once per submap while map owns the loaded grid.
        // This read-only view ends with this synchronous rebuild; field contents
        // and the evaluator's tile traversal order remain unchanged.
        cata::mdarray<const submap *, point_bub_sm> field_submaps = {};
        if( visibility_variables_cache.clairvoyance_field ) {
            for( int x = 0; x < std::min( my_MAPSIZE, MAPSIZE ); ++x ) {
                for( int y = 0; y < std::min( my_MAPSIZE, MAPSIZE ); ++y ) {
                    if( inbounds( tripoint_bub_ms( x * SEEX, y * SEEY, zlev ) ) ) {
                        const size_t index = get_nonant( tripoint_rel_sm( x, y, zlev ) );
                        // Leave invalid/unloaded cells to the usual field_at fallback.
                        if( index < grid.size() ) {
                            field_submaps[x][y] = grid[index];
                        }
                    }
                }
            }
        }

        rebuild_visibility_cache_grid( *this, get_cache( zlev ), zlev,
                                       visibility_variables_cache, field_submaps, sm_squares_seen );

        for( int gridx = 0; gridx < my_MAPSIZE; gridx++ ) {
            for( int gridy = 0; gridy < my_MAPSIZE; gridy++ ) {
                if( sm_squares_seen[gridx][gridy] > 36 ) { // 25% of the submap is visible
                    const tripoint sm( gridx, gridy, 0 );
                    const tripoint_abs_sm abs_sm = map::abs_sub + sm;
                    const tripoint_abs_omt abs_omt = project_to<coords::omt>( abs_sm );
                    overmap_buffer.set_seen( abs_omt, om_vision_level::full );
                }
            }
        }
        visibility_variables_cache.cached_levels.set( zlev + OVERMAP_DEPTH );
    }

    set_draw_points_cache_dirty();

    visibility_variables_cache.last_pos = pos;
    visibility_variables_cache.last_zlev = zlev;
    visibility_variables_cache.visibility_cache_dirty = false;
}


void map::invalidate_visibility_cache()
{
    visibility_variables_cache.visibility_cache_dirty = true;
}


const visibility_variables &map::get_visibility_variables_cache() const
{
    return visibility_variables_cache;
}


visibility_type map::get_visibility( const lit_level ll,
                                     const visibility_variables &cache ) const
{
    switch( ll ) {
        case lit_level::DARK:
            // can't see this square at all
            if( cache.u_is_boomered ) {
                return visibility_type::BOOMER_DARK;
            } else {
                return visibility_type::DARK;
            }
        case lit_level::BRIGHT_ONLY:
            // can only tell that this square is bright
            if( cache.u_is_boomered ) {
                return visibility_type::BOOMER;
            } else {
                return visibility_type::LIT;
            }

        case lit_level::LOW:
        // low light, square visible in monochrome
        case lit_level::LIT:
        // normal light
        case lit_level::BRIGHT:
            // bright light
            return visibility_type::CLEAR;
        case lit_level::BLANK:
        case lit_level::MEMORIZED:
            if( cache.u_is_boomered ) {
                return visibility_type::BOOMER_DARK;
            } else {
                return visibility_type::HIDDEN;
            }
    }
    return visibility_type::HIDDEN;
}


bool map::sees( const tripoint_bub_ms &F, const tripoint_bub_ms &T, const int range,
                bool with_fields ) const
{
    int dummy = 0;
    return sees( F, T, range, dummy, with_fields );
}


// TODO: Change this to a hash function on the map implementation. This will also allow us to
// account for the complete lack of entropy in the top 16 bits.
point map::sees_cache_key( const tripoint_bub_ms &from, const tripoint_bub_ms &to ) const
{
    // Canonicalize the order of the tripoints so the cache is reflexive.
    const tripoint_bub_ms &min = from < to ? from : to;
    const tripoint_bub_ms &max = !( from < to ) ? from : to;

    // A little gross, just pack the values into an integer.
    return point(
               min.x() << 20 | min.y() << 10 | ( min.z() + OVERMAP_DEPTH ),
               max.x() << 20 | max.y() << 10 | ( max.z() + OVERMAP_DEPTH )
           );
}


/**
 * This one is internal-only, we don't want to expose the slope tweaking ickiness outside the map class.
 **/
bool map::sees( const tripoint_bub_ms &F, const tripoint_bub_ms &T, const int range,
                int &bresenham_slope, bool with_fields, bool allow_cached ) const
{
    bool ( map:: * f_transparent )( const tripoint_bub_ms & p ) const =
        with_fields ? &map::is_transparent : &map::is_transparent_wo_fields;
    lru_cache_t &skew_cache = with_fields ? skew_vision_cache : skew_vision_wo_fields_cache;
    if( std::abs( F.z() - T.z() ) > fov_3d_z_range ||
        ( range >= 0 && range < rl_dist( F, T ) ) ||
        !inbounds( T ) ) {
        bresenham_slope = 0;
        return false; // Out of range!
    }
    const point key = sees_cache_key( F, T );
    if( allow_cached ) {
        char cached = skew_cache.get( key, -1 );
        if( cached != -1 ) {
            return cached > 0;
        }
    }
    bool visible = true;

    // Ugly `if` for now
    if( F.z() == T.z() ) {
        bresenham_2d( F.xy(), T.xy(), bresenham_slope,
        [this, f_transparent, &visible, &T]( const point_bub_ms & new_point ) {
            // Exit before checking the last square, it's still visible even if opaque.
            if( new_point.x() == T.x() && new_point.y() == T.y() ) {
                return false;
            }
            if( !( this->*f_transparent )( { new_point.x(), new_point.y(), T.z()} ) ) {
                visible = false;
                return false;
            }
            return true;
        } );
        skew_cache.insert( 100000, key, visible ? 1 : 0 );
        return visible;
    }

    tripoint_bub_ms last_point = F;
    bresenham( F, T, bresenham_slope, 0,
    [this, f_transparent, &visible, &T, &last_point]( const tripoint_bub_ms & new_point ) {
        // Exit before checking the last square if it's not a vertical transition,
        // it's still visible even if opaque.
        if( new_point == T && last_point.z() == T.z() ) {
            return false;
        }

        // TODO: Allow transparent floors (and cache them!)
        if( new_point.z() == last_point.z() ) {
            if( !( this->*f_transparent )( new_point ) ) {
                visible = false;
                return false;
            }
        } else {
            const int max_z = std::max( new_point.z(), last_point.z() );
            if( ( has_floor_or_support( { point_bub_ms( new_point.xy() ), max_z } ) ||
                  !( this->*f_transparent )( { point_bub_ms( new_point.xy() ), last_point.z()} ) ) &&
                ( has_floor_or_support( { point_bub_ms( last_point.xy() ), max_z } ) ||
                  !( this->*f_transparent )( { point_bub_ms( last_point.xy() ), new_point.z()} ) ) ) {
                visible = false;
                return false;
            }
        }

        last_point = new_point;
        return true;
    } );
    skew_cache.insert( 100000, key, visible ? 1 : 0 );
    return visible;
}


int map::obstacle_coverage( const tripoint_bub_ms &loc1, const tripoint_bub_ms &loc2 ) const
{
    // Can't hide if you are standing on furniture, or non-flat slowing-down terrain tile.
    if( furn( loc2 ).obj().id || ( move_cost( loc2 ) > 2 &&
                                   !has_flag_ter( ter_furn_flag::TFLAG_FLAT, loc2 ) ) ) {
        return 0;
    }
    const point a( std::abs( loc1.x() - loc2.x() ) * 2, std::abs( loc1.y() - loc2.y() ) * 2 );
    int offset = std::min( a.x, a.y ) - ( std::max( a.x, a.y ) / 2 );
    tripoint_bub_ms obstaclepos;
    bresenham( loc2, loc1, offset, 0, [&obstaclepos]( const tripoint_bub_ms & new_point ) {
        // Only adjacent tile between you and enemy is checked for cover.
        obstaclepos = new_point;
        return false;
    } );
    if( const furn_id &obstacle_f = furn( tripoint_bub_ms( obstaclepos ) ) ) {
        return obstacle_f->coverage;
    }
    if( const optional_vpart_position vp = veh_at( tripoint_bub_ms( obstaclepos ) ) ) {
        if( vp->obstacle_at_part() ) {
            return 60;
        } else if( !vp->part_with_feature( VPFLAG_AISLE, true ) ) {
            return 45;
        }
    }
    return ter( obstaclepos )->coverage;
}


int map::ledge_coverage( const Creature &viewer, const tripoint_bub_ms &target_p ) const
{
    tripoint_bub_ms viewer_p = observer_position( viewer );
    creature_size viewer_size = viewer.get_size();

    // Viewer eye level from ground in grids
    float eye_level = 1.0f;
    switch( viewer_size ) {
        case creature_size::medium:
            break;
        case creature_size::tiny:
            eye_level = 0.4f;
            break;
        case creature_size::small:
            eye_level = 0.7f;
            break;
        case creature_size::large:
            eye_level = 1.3f;
            break;
        case creature_size::huge:
            eye_level = 1.6f;
            break;
        case creature_size::num_sizes:
            debugmsg( "ERROR: Creature has invalid size class." );
            break;
    }
    // Viewer eye level crouch / prone multipliers
    const Character *viewer_ch = viewer.as_character();
    if( viewer_ch && !observer_standing( *viewer_ch ) ) {
        if( viewer_ch->is_crouching() ) {
            eye_level *= 0.5;
        } else if( viewer_ch->is_prone() ) {
            eye_level *= 0.275;
        }
    }
    // Viewer eye level is higher when standing on furniture
    const furn_id &viewer_furn = furn( viewer_p );
    if( viewer_furn.obj().id ) {
        eye_level += viewer_furn->coverage * 0.01f;
    }

    return ledge_coverage( viewer_p, target_p, eye_level );
}


int map::ledge_coverage( const tripoint_bub_ms &viewer_p, const tripoint_bub_ms &target_p,
                         const float &eye_level ) const
{
    if( viewer_p.z() == target_p.z() ) {
        return 0;
    }

    // Find ledge between viewer and target
    // Only the first ledge found is calculated for performance reasons
    tripoint_bub_ms high_p;
    tripoint_bub_ms low_p;
    if( viewer_p.z() > target_p.z() ) {
        high_p = viewer_p;
        low_p = target_p;
    } else {
        high_p = target_p;
        low_p = viewer_p;
    }
    tripoint_bub_ms ledge_p = high_p;
    bresenham( tripoint_bub_ms( low_p.xy(), high_p.z() ), high_p, 0, 0, [this,
    &ledge_p]( const tripoint_bub_ms & new_point ) {
        if( dont_draw_lower_floor( new_point ) ) {
            ledge_p = new_point;
            return false;
        }
        return true;
    } );

    // Height of each z-level in grids
    const float zlevel_to_grid_ratio = 2.0f;
    float dist_to_ledge_base = trig_dist( viewer_p, tripoint_bub_ms( ledge_p.x(), ledge_p.y(),
        viewer_p.z() ) );
    // Adjustment to ledge distance because ledge is assumed to be between two grids
    dist_to_ledge_base += ( viewer_p.z() < target_p.z() ) ? -0.5f : 0.5f;
    const float flat_dist = trig_dist( viewer_p, tripoint_bub_ms( target_p.xy(), viewer_p.z() ) );
    // Absolute level of viewer's eye
    const float abs_eye_z = viewer_p.z() * zlevel_to_grid_ratio + eye_level;
    // "Opposite" of the angle between the eye level and ledge
    const float eye_ledge_z_delta = ( ledge_p.z() * zlevel_to_grid_ratio ) - abs_eye_z;
    const float tangent = eye_ledge_z_delta / dist_to_ledge_base;
    // Absolute level concealed by ledge, anything below this point is invisible
    const float covered_z = abs_eye_z + ( tangent * flat_dist );
    // Ledge coverage given by comparing covered_z and the absolute z of the target space
    float ledge_coverage = ( covered_z - target_p.z() * zlevel_to_grid_ratio ) * 100;

    // Early exit if the tile is definitely not covered
    if( ledge_coverage < 0 ) {
        return 0;
    }
    // Target has a coverage penalty when standing on furniture
    const furn_id &target_furn = furn( target_p );
    if( target_furn ) {
        ledge_coverage -= target_furn->coverage;
    }

    return std::max( ledge_coverage, 0.0f );
}


int map::coverage( const tripoint_bub_ms &p ) const
{
    if( const optional_vpart_position vp = veh_at( p ) ) {
        if( vp->obstacle_at_part() ) {
            return 60;
        }
        std::optional<vpart_reference> part = vp->part_with_feature( VPFLAG_OBSTACLE, true, true );
        if( !( part && part->has_feature( VPFLAG_OPENABLE ) && part->part().open ) &&
            !vp->part_with_feature( VPFLAG_AISLE, true ) ) {
            return 45;
        }
    }
    if( const furn_id &obstacle_f = furn( p ) ) {
        return obstacle_f->coverage;
    }
    return ter( p )->coverage;
}


bool map::has_potential_los( const tripoint_bub_ms &from, const tripoint_bub_ms &to ) const
{
    const point key = sees_cache_key( from, to );
    char cached = skew_vision_cache.get( key, -1 );
    if( cached != -1 ) {
        return cached > 0;
    }
    return true;
}
