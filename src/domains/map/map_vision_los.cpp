#include "map_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

static const efftype_id effect_boomered( "boomered" );
static const field_type_str_id field_fd_clairvoyant( "fd_clairvoyant" );

namespace
{

std::size_t map_nonant_index( const map &m, const int x, const int y, const int z )
{
    return m.get_nonant( tripoint_rel_sm( x, y, z ) );
}

void populate_clairvoyance_field_submaps(
    const map &map_self, const int zlev, const int grid_mapsize,
    const std::vector<submap *> &raw_grid,
    cata::mdarray<const submap *, point_bub_sm> &field_submaps )
{
    for( int x = 0; x < std::min( grid_mapsize, MAPSIZE ); ++x ) {
        for( int y = 0; y < std::min( grid_mapsize, MAPSIZE ); ++y ) {
            if( map_self.inbounds( tripoint_bub_ms( x * SEEX, y * SEEY, zlev ) ) ) {
                const std::size_t index = map_nonant_index( map_self, x, y, zlev );
                // Leave invalid/unloaded cells to the usual field_at fallback.
                if( index < raw_grid.size() ) {
                    field_submaps[x][y] = raw_grid[index];
                }
            }
        }
    }
}

bool level_has_clairvoyance_field(
    const map &map_self, const int zlev, const int grid_mapsize,
    const std::vector<submap *> &raw_grid, const field_type_id &clairvoyance_field )
{
    const int limit = std::min( grid_mapsize, MAPSIZE );
    for( int x = 0; x < limit; ++x ) {
        for( int y = 0; y < limit; ++y ) {
            if( !map_self.inbounds( tripoint_bub_ms( x * SEEX, y * SEEY, zlev ) ) ) {
                continue;
            }
            const std::size_t index = map_nonant_index( map_self, x, y, zlev );
            if( index >= raw_grid.size() ) {
                continue;
            }
            const submap *const sm = raw_grid[index];
            if( sm == nullptr || sm->field_count <= 0 || sm->is_uniform() ) {
                continue;
            }
            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    const field &f = sm->get_field( point_sm_ms( sx, sy ) );
                    if( f.field_count() > 0 && f.find_field( clairvoyance_field ) != nullptr ) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

void mark_seen_overmap_tiles(
    overmapbuffer *const omb, const tripoint_abs_sm &abs_sub, const int grid_mapsize,
    const cata::mdarray<int, point_bub_sm> &sm_squares_seen )
{
    if( omb == nullptr ) {
        return;
    }
    for( int gridx = 0; gridx < grid_mapsize; gridx++ ) {
        for( int gridy = 0; gridy < grid_mapsize; gridy++ ) {
            if( sm_squares_seen[gridx][gridy] > 36 ) { // 25% of the submap is visible
                const tripoint sm( gridx, gridy, 0 );
                const tripoint_abs_sm abs_sm = abs_sub + sm;
                const tripoint_abs_omt abs_omt = project_to<coords::omt>( abs_sm );
                omb->set_seen( abs_omt, om_vision_level::full );
            }
        }
    }
}

} // namespace


void map::update_visibility_cache( const int zlev )
{
    CATA_PROFILE_SCOPE();
    if( world() == nullptr || world()->primary_character() == nullptr || !inbounds_z( zlev ) ) {
        return;
    }
    Character &player_character = world()->player();
    const tripoint_bub_ms pos = ccb::domains::maps::observer_position( *this,  player_character );

    const float vision_threshold = ccb::domains::character::get_vision_threshold( player_character,
                                   get_cache_ref( pos.z() ).lm[pos.x()][pos.y()].max() );
    const int clairvoyance = ccb::domains::character::clairvoyance( player_character );
    const int unimpaired_range = ccb::domains::character::unimpaired_range( player_character );
    const int light_level = static_cast<int>( ccb::domains::game::light_level( *world(), zlev ) );
    const bool sight_impaired = ccb::domains::character::sight_impaired( player_character );
    const bool boomered = player_character.has_effect( effect_boomered );
    // Perception can change before a render-driven map-cache rebuild.
    const bool perception_changed = vision_threshold !=
                                    cache_state_.visibility_variables_cache.vision_threshold ||
                                    clairvoyance != cache_state_.visibility_variables_cache.u_clairvoyance ||
                                    sight_impaired != cache_state_.visibility_variables_cache.u_sight_impaired ||
                                    boomered != cache_state_.visibility_variables_cache.u_is_boomered ||
                                    unimpaired_range != cache_state_.visibility_variables_cache.u_unimpaired_range ||
                                    ( zlev == cache_state_.visibility_variables_cache.last_zlev &&
                                      light_level != cache_state_.visibility_variables_cache.g_light_level );
    const bool pos_changed = pos != cache_state_.visibility_variables_cache.last_pos;
    if( !cache_state_.visibility_variables_cache.visibility_cache_dirty && !perception_changed &&
        !pos_changed &&
        zlev == cache_state_.visibility_variables_cache.last_zlev ) {
        return;
    }

    if( cache_state_.visibility_variables_cache.visibility_cache_dirty ||
        pos_changed || perception_changed ) {
        cache_state_.visibility_variables_cache.cached_levels.reset();
    }
    const bool rebuild_level = !cache_state_.visibility_variables_cache.cached_levels[layer_for_z(
                                   zlev )];
    if( rebuild_level &&
        pos.z() - zlev < ccb::domains::maps::observer_z_range( *this,  player_character ) &&
        zlev > min_z() ) {
        update_visibility_cache( zlev - 1 );
    }
    // Common variables describe the requested level even when its grid is reused.
    cache_state_.visibility_variables_cache.variables_set = true; // Not used yet
    cache_state_.visibility_variables_cache.g_light_level = light_level;
    cache_state_.visibility_variables_cache.vision_threshold = vision_threshold;
    cache_state_.visibility_variables_cache.u_clairvoyance = clairvoyance;
    cache_state_.visibility_variables_cache.u_unimpaired_range = unimpaired_range;
    cache_state_.visibility_variables_cache.u_sight_impaired = sight_impaired;
    cache_state_.visibility_variables_cache.u_is_boomered = boomered;
    cache_state_.visibility_variables_cache.clairvoyance_field.reset();
    if( field_fd_clairvoyant.is_valid() ) {
        cache_state_.visibility_variables_cache.clairvoyance_field = field_fd_clairvoyant;
    }

    bool vis_changed = perception_changed || pos_changed;
    if( rebuild_level ) {
        level_cache &ch = get_cache( zlev );
        const bool is_aiming = player_character.body_state().recoil < MAX_RECOIL;
        const bool level_clairvoyance_field =
            cache_state_.visibility_variables_cache.clairvoyance_field.has_value() &&
            level_has_clairvoyance_field(
                *this, zlev, grid_view_.mapsize(), grid_view_.raw_grid(),
                *cache_state_.visibility_variables_cache.clairvoyance_field );
        const bool blank_fast_path =
            !is_aiming && clairvoyance <= 0 && !level_clairvoyance_field &&
            ch.seen_cache_empty && ch.camera_cache_empty;
        if( blank_fast_path ) {
            if( !ch.visibility_cache_all_blank ) {
                std::uninitialized_fill_n(
                    &ch.visibility_cache[0][0], MAPSIZE_X * MAPSIZE_Y, lit_level::BLANK );
                ch.visibility_cache_all_blank = true;
                ch.visibility_generation = next_cache_generation();
                vis_changed = true;
            }
            cache_state_.visibility_variables_cache.cached_levels.set( layer_for_z( zlev ) );
        } else {
            ch.visibility_cache_all_blank = false;
            ch.visibility_generation = next_cache_generation();
            vis_changed = true;
            cata::mdarray<int, point_bub_sm> sm_squares_seen = {};
            // Resolve field storage once per submap while map owns the loaded grid.
            // This read-only view ends with this synchronous rebuild; field contents
            // and the evaluator's tile traversal order remain unchanged.
            cata::mdarray<const submap *, point_bub_sm> field_submaps = {};
            if( cache_state_.visibility_variables_cache.clairvoyance_field ) {
                populate_clairvoyance_field_submaps(
                    *this, zlev, grid_view_.mapsize(), grid_view_.raw_grid(), field_submaps );
            }

            rebuild_visibility_cache_grid( *this, ch, zlev,
                                           cache_state_.visibility_variables_cache, field_submaps, sm_squares_seen );

            mark_seen_overmap_tiles(
                world()->overmaps(), map::abs_sub, grid_view_.mapsize(), sm_squares_seen );
            cache_state_.visibility_variables_cache.cached_levels.set( layer_for_z( zlev ) );
        }
    }

    if( vis_changed ) {
        set_draw_points_cache_dirty();
    }

    cache_state_.visibility_variables_cache.last_pos = pos;
    cache_state_.visibility_variables_cache.last_zlev = zlev;
    cache_state_.visibility_variables_cache.visibility_cache_dirty = false;
}


void map::invalidate_visibility_cache()
{
    cache_state_.visibility_variables_cache.visibility_cache_dirty = true;
}


const visibility_variables &map::get_visibility_variables_cache() const
{
    return cache_state_.visibility_variables_cache;
}


visibility_type ccb::domains::maps::get_visibility( const map &/*map_self*/, const lit_level ll,
        const visibility_variables &cache )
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
point ccb::domains::maps::sees_cache_key( const map &map_self, const tripoint_bub_ms &from,
        const tripoint_bub_ms &to )
{
    // Canonicalize the order of the tripoints so the cache is reflexive.
    const tripoint_bub_ms &min = from < to ? from : to;
    const tripoint_bub_ms &max = !( from < to ) ? from : to;

    // A little gross, just pack the values into an integer.
    return point(
               min.x() << 20 | min.y() << 10 | map_self.layer_for_z( min.z() ),
               max.x() << 20 | max.y() << 10 | map_self.layer_for_z( max.z() )
           );
}


/**
 * This one is internal-only, we don't want to expose the slope tweaking ickiness outside the map class.
 **/
bool map::sees( const tripoint_bub_ms &F, const tripoint_bub_ms &T, const int range,
                int &bresenham_slope, bool with_fields, bool allow_cached ) const
{
    bool ( *f_transparent )( const map &, const tripoint_bub_ms & ) =
        with_fields ? &ccb::domains::maps::is_transparent : &ccb::domains::maps::is_transparent_wo_fields;
    ccb::domains::maps::MapCacheState::lru_cache_t &skew_cache = with_fields ?
            cache_state_.skew_vision_cache : cache_state_.skew_vision_wo_fields_cache;
    if( std::abs( F.z() - T.z() ) > z_range() ||
        ( range >= 0 && range < rl_dist( F, T ) ) ||
        !inbounds( T ) ) {
        bresenham_slope = 0;
        return false; // Out of range!
    }
    const point key = ccb::domains::maps::sees_cache_key( *this,  F, T );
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
            if( !f_transparent( *this, { new_point.x(), new_point.y(), T.z()} ) ) {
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
            if( !f_transparent( *this, new_point ) ) {
                visible = false;
                return false;
            }
        } else {
            const int max_z = std::max( new_point.z(), last_point.z() );
            if( ( ccb::domains::maps::has_floor_or_support( *this,  { point_bub_ms( new_point.xy() ), max_z } )
                  ||
                  !f_transparent( *this, { point_bub_ms( new_point.xy() ), last_point.z()} ) ) &&
                ( ccb::domains::maps::has_floor_or_support( *this,  { point_bub_ms( last_point.xy() ), max_z } ) ||
                  !f_transparent( *this, { point_bub_ms( last_point.xy() ), new_point.z()} ) ) ) {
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


int ccb::domains::maps::obstacle_coverage( const map &map_self,  const tripoint_bub_ms &loc1,
        const tripoint_bub_ms &loc2 )
{
    // Can't hide if you are standing on furniture, or non-flat slowing-down terrain tile.
    if( map_self.furn( loc2 ).obj().id || ( map_self.move_cost( loc2 ) > 2 &&
                                            !map_self.has_flag_ter( ter_furn_flag::TFLAG_FLAT, loc2 ) ) ) {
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
    if( const furn_id &obstacle_f = map_self.furn( tripoint_bub_ms( obstaclepos ) ) ) {
        return obstacle_f->coverage;
    }
    if( const optional_vpart_position vp = map_self.veh_at( tripoint_bub_ms( obstaclepos ) ) ) {
        if( vp->obstacle_at_part() ) {
            return 60;
        } else if( !vp->part_with_feature( VPFLAG_AISLE, true ) ) {
            return 45;
        }
    }
    return map_self.ter( obstaclepos )->coverage;
}


double Character::eye_level_stance_multiplier( const map &here ) const
{
    if( !ccb::domains::maps::observer_standing( here, *this ) ) {
        if( is_crouching() ) {
            return 0.5;
        } else if( is_prone() ) {
            return 0.275;
        }
    }
    return 1.0;
}

int ccb::domains::maps::ledge_coverage( const map &map_self,  const Creature &viewer,
                                        const tripoint_bub_ms &target_p )
{
    tripoint_bub_ms viewer_p = ccb::domains::maps::observer_position( map_self,  viewer );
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
    eye_level *= viewer.eye_level_stance_multiplier( map_self );
    // Viewer eye level is higher when standing on furniture
    const furn_id &viewer_furn = map_self.furn( viewer_p );
    if( viewer_furn.obj().id ) {
        eye_level += viewer_furn->coverage * 0.01f;
    }

    return ccb::domains::maps::ledge_coverage( map_self,  viewer_p, target_p, eye_level );
}


int ccb::domains::maps::ledge_coverage( const map &map_self,  const tripoint_bub_ms &viewer_p,
                                        const tripoint_bub_ms &target_p,
                                        const float &eye_level )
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
    bresenham( tripoint_bub_ms( low_p.xy(), high_p.z() ), high_p, 0, 0, [&map_self,
    &ledge_p]( const tripoint_bub_ms & new_point ) {
        if( ccb::domains::maps::dont_draw_lower_floor( map_self,  new_point ) ) {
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
    const furn_id &target_furn = map_self.furn( target_p );
    if( target_furn ) {
        ledge_coverage -= target_furn->coverage;
    }

    return std::max( ledge_coverage, 0.0f );
}


int ccb::domains::maps::coverage( const map &map_self,  const tripoint_bub_ms &p )
{
    if( const optional_vpart_position vp = map_self.veh_at( p ) ) {
        if( vp->obstacle_at_part() ) {
            return 60;
        }
        std::optional<vpart_reference> part = vp->part_with_feature( VPFLAG_OBSTACLE, true, true );
        if( !( part && part->has_feature( VPFLAG_OPENABLE ) && part->part().open ) &&
            !vp->part_with_feature( VPFLAG_AISLE, true ) ) {
            return 45;
        }
    }
    if( const furn_id &obstacle_f = map_self.furn( p ) ) {
        return obstacle_f->coverage;
    }
    return map_self.ter( p )->coverage;
}


bool ccb::domains::maps::has_potential_los( const map &map_self,  const tripoint_bub_ms &from,
        const tripoint_bub_ms &to )
{
    const point key = ccb::domains::maps::sees_cache_key( map_self,  from, to );
    char cached = map_self.cache_state().skew_vision_cache.get( key, -1 );
    if( cached != -1 ) {
        return cached > 0;
    }
    return true;
}
