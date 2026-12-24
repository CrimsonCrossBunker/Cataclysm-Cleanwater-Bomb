#include "map_internal.h"
#include "domains/map/map_lazy_z.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/rng.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/npc/npc.h"
#include "domains/creatures/monster.h"
static const efftype_id effect_crushed( "crushed" );
static const furn_str_id furn_f_clear( "f_clear" );
static const furn_str_id furn_f_rubble( "f_rubble" );
static const ter_str_id ter_t_dirtmound( "t_dirtmound" );


bool map::has_furn( const tripoint_bub_ms &p ) const
{
    return furn( p ) != furn_str_id::NULL_ID();
}


furn_id map::furn( const tripoint_bub_ms p ) const
{
    if( !inbounds( p ) ) {
        return furn_str_id::NULL_ID();
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried process furniture at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return furn_str_id::NULL_ID();
    }

    return current_submap->get_furn( l );
}


bool map::furn_set( const tripoint_bub_ms &p, const furn_id &new_furniture, const bool furn_reset,
                    bool avoid_creatures, bool allow_on_open_air )
{
    if( !inbounds( p ) ) {
        debugmsg( "map::furn_set %s out of bounds", p.to_string() );
        return false;
    }
    if( avoid_creatures && world() != nullptr && world()->creatures() != nullptr ) {
        Creature *c = world()->creatures()->creature_at( get_abs( p ), true );
        if( c ) {
            return false;
        }
    }
    if( !cache_state_.mapgen_in_progress ) {
        if( const submap *const probe_sm = unsafe_get_submap_at( p );
            probe_sm != nullptr && probe_sm->is_deferred_mapgen() ) {
            ccb::domains::maps::materialize_deferred_at_bub( *this, p );
        }
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set furniture at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }
    const furn_id &new_target_furniture = new_furniture == furn_f_clear ? furn_str_id::NULL_ID() :
                                          new_furniture;
    const furn_id old_id = current_submap->get_furn( l );
    if( old_id == new_target_furniture ) {
        // Nothing changed
        return true;
    }

    if( !cache_state_.mapgen_in_progress ) {
        // TODO: Consider evaluating whether this is a "meaningful" adjustment instead of just any edit.
        current_submap->player_adjusted_map = true;
    }
    current_submap->set_furn( l, new_target_furniture );
    current_submap->set_map_damage( point_sm_ms( l ), 0 );
    ccb::domains::maps::clear_original_terrain_at( *this,  p );

    // Set the dirty flags
    const furn_t &old_f = old_id.obj();
    const furn_t &new_f = new_target_furniture.obj();

    bool result = true;

    if( !allow_on_open_air && current_submap->is_open_air( l ) &&
        !new_f.has_flag( ter_furn_flag::TFLAG_ALLOW_ON_OPEN_AIR ) &&
        !new_f.has_flag( ter_furn_flag::TFLAG_FLOATS_IN_AIR ) &&
        new_target_furniture != furn_str_id::NULL_ID() ) {
        const ter_id &current_ter = current_submap->get_ter( l );
        debugmsg( "Setting furniture %s at %s where terrain is %s (which is_open_air)\n"
                  "If this is intentional, set the ALLOW_ON_OPEN_AIR flag on the furniture",
                  new_target_furniture.id().str(), p.to_string(), current_ter.id().str() );
        result = false;
    }

    if( new_f.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        const ter_id soil = current_submap->get_ter( l );
        if( north_america::canonical_soil( soil ) == ter_t_dirtmound ) {
            ter_set( p, north_america::planted_soil( soil ) );
        }
    }

    // A removed/replaced cell is no longer the held object, even if a later
    // operation puts the same furniture type back. Native dragging explicitly
    // transfers only its operator's hold to the destination after the move.
    if( !cache_state_.mapgen_in_progress && world() != nullptr &&
        world()->active_map_context() != nullptr && this == &world()->current_map() ) {
        const auto invalidate = [&]( Character & who ) {
            if( who.get_grab_type() != object_type::FURNITURE ) {
                return;
            }
            ccb::domains::character::invalidate_grabbed_furniture( who,  get_abs( p ) );
            if( !furn_reset && who.pos_bub() + who.body_state().grab_point == p && !new_f.is_movable() ) {
                who.add_msg_if_player( _( "The %s you were grabbing is destroyed!" ), old_f.name() );
                who.grab( object_type::NONE );
            }
        };
        if( Character *const u = world()->primary_avatar() ) {
            invalidate( *u );
        }
        if( creature_tracker *const creatures = world()->creatures() ) {
            for( npc &who : creatures->all_npcs() ) {
                invalidate( who );
            }
        }
    }
    // If a creature was crushed under a rubble -> free it
    if( old_id == furn_f_rubble && new_target_furniture == furn_str_id::NULL_ID() &&
        world() != nullptr && world()->creatures() != nullptr ) {
        Creature *c = world()->creatures()->creature_at( p );
        if( c ) {
            c->remove_effect( effect_crushed );
        }
    }
    ccb::internal::map_split::visit_tile_views( *this, p, [&]( map & view,
    const tripoint_bub_ms & local ) {
        ccb::domains::maps::refresh_furniture_cache( view,  local, old_f, new_f );
    } );
    if( Character *const player_character = world() != nullptr ? world()->primary_avatar() : nullptr ) {
        if( player_character->sees( *this, p ) ) {
            ccb::domains::character::memorize_clear_decoration( *player_character, get_abs( p ), "f_" );
        }
    }
    if( ( old_f.movecost < 0 ) != ( new_f.movecost < 0 ) ||
        old_f.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) !=
        new_f.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        if( world() != nullptr && world()->creatures() != nullptr ) {
            world()->creatures()->invalidate_reachability_cache();
        }
    }
    ccb::domains::maps::support_dirty( *this,  p );
    ccb::domains::maps::support_dirty( *this,  p + tripoint::above );

    return result;
}


void ccb::domains::maps::refresh_furniture_cache( map &map_self,  const tripoint_bub_ms &p,
        const furn_t &old_f,
        const furn_t &new_f )
{
    if( !old_f.emissions.empty() || !new_f.emissions.empty() ) {
        ccb::internal::map_split::update_tile_index( map_self.indices().field_furn_locs, p,
                !new_f.emissions.empty() );
    }
    if( old_f.has_flag( ter_furn_flag::TFLAG_PLANT ) != new_f.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        if( new_f.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
            map_self.indices().crop_locs.insert( p );
        } else {
            map_self.indices().crop_locs.erase( p );
        }
    }
    if( old_f.transparent != new_f.transparent ||
        old_f.has_flag( ter_furn_flag::TFLAG_TRANSLUCENT ) != new_f.has_flag(
            ter_furn_flag::TFLAG_TRANSLUCENT ) ) {
        map_self.set_transparency_cache_dirty( p );
        map_self.set_seen_cache_dirty( p );
    }

    if( old_f.light_emitted != new_f.light_emitted ||
        old_f.light_color != new_f.light_color ) {
        ccb::domains::maps::set_lightmap_cache_dirty( map_self,  p.z() );
    }

    if( old_f.has_flag( ter_furn_flag::TFLAG_INDOORS ) != new_f.has_flag(
            ter_furn_flag::TFLAG_INDOORS ) ) {
        map_self.set_outside_cache_dirty( p.z() );
    }

    if( old_f.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) != new_f.has_flag(
            ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        map_self.set_floor_cache_dirty( p.z() );
        map_self.set_seen_cache_dirty( p );
    }

    if( old_f.has_flag( ter_furn_flag::TFLAG_SUN_ROOF_ABOVE ) != new_f.has_flag(
            ter_furn_flag::TFLAG_SUN_ROOF_ABOVE ) ) {
        map_self.set_floor_cache_dirty( p.z() + 1 );
    }

    ccb::domains::maps::invalidate_max_populated_zlev( map_self,  p.z() );

    ccb::domains::maps::memory_cache_dec_set_dirty( map_self,  p, true );
    map_self.set_pathfinding_cache_dirty( p );
    map_self.set_draw_points_cache_dirty();
}


bool ccb::domains::maps::can_move_furniture( const map &map_self,  const tripoint_bub_ms &pos,
        Character *you )
{
    if( !you ) {
        return false;
    }
    const furn_t &furniture_type = map_self.furn( pos ).obj();
    int required_str = furniture_type.move_str_req;

    // Object can not be moved (or nothing there)
    if( required_str < 0 ) {
        return false;
    }

    ///\EFFECT_STR determines what furniture the player can move
    int adjusted_str = you->get_str();
    if( you->is_mounted() ) {
        auto *mons = you->body_state().mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) &&
            ccb::domains::creatures::mech_str_addition( *mons ) != 0 ) {
            adjusted_str = ccb::domains::creatures::mech_str_addition( *mons );
        }
    }
    return adjusted_str >= required_str;
}


std::string map::furnname( const tripoint_bub_ms &p )
{
    const furn_t &f = furn( p ).obj();
    if( f.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        // Can't use item_stack::only_item() since there might be fertilizer
        map_stack items = i_at( p );
        const map_stack::iterator seed = std::find_if( items.begin(), items.end(), []( const item & it ) {
            return it.is_seed();
        } );
        if( seed == items.end() ) {
            debugmsg( "Missing seed for plant at (%d, %d, %d)", p.x(), p.y(), p.z() );
            return "null";
        }
        const std::string &plant = ccb::domains::items::get_plant_name( *( seed ) );
        return string_format( "%s (%s)", f.name(), plant );
    } else {
        return f.name();
    }
}


bool map::has_flag( const std::string &flag, const tripoint_bub_ms &p ) const
{
    return has_flag_ter_or_furn( flag, p ); // Does bound checking
}


bool map::can_put_items( const tripoint_bub_ms &p ) const
{
    return can_put_items_ter_furn( p ) || veh_at( p ).cargo().has_value();
}


bool map::can_put_items_ter_furn( const tripoint_bub_ms &p ) const
{
    return !has_flag( ter_furn_flag::TFLAG_NOITEM, p ) && !has_flag( ter_furn_flag::TFLAG_SEALED, p );
}


bool map::has_flag_ter( const std::string &flag, const tripoint_bub_ms &p ) const
{
    return ter( p ).obj().has_flag( flag );
}


bool map::has_flag_furn( const std::string &flag, const tripoint_bub_ms &p ) const
{
    return furn( p ).obj().has_flag( flag );
}


bool map::has_flag_ter_or_furn( const std::string &flag, const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to process terrain at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }

    return current_submap->get_ter( l ).obj().has_flag( flag ) ||
           current_submap->get_furn( l ).obj().has_flag( flag );
}


bool map::has_flag( const ter_furn_flag flag, const tripoint_bub_ms &p ) const
{
    return has_flag_ter_or_furn( flag, p ); // Does bound checking
}


bool map::has_flag_ter( const ter_furn_flag flag, const tripoint_bub_ms &p ) const
{
    return ter( p ).obj().has_flag( flag );
}


bool map::has_flag_furn( const ter_furn_flag flag, const tripoint_bub_ms &p ) const
{
    return furn( p ).obj().has_flag( flag );
}


bool map::has_flag_ter_or_furn( const ter_furn_flag flag, const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to process terrain at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }

    return current_submap->get_ter( l ).obj().has_flag( flag ) ||
           current_submap->get_furn( l ).obj().has_flag( flag );
}


bool map::on_matching_stairs( const tripoint_bub_ms &a, const tripoint_bub_ms &b ) const
{
    if( a.xy() != b.xy() ) {
        return false;
    }
    const int dz = b.z() - a.z();
    if( std::abs( dz ) != 1 ) {
        return false;
    }
    const tripoint_bub_ms &lower = dz > 0 ? a : b;
    const tripoint_bub_ms &upper = dz > 0 ? b : a;
    if( has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, lower ) ||
        has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, upper ) ) {
        return false;
    }
    return has_flag( ter_furn_flag::TFLAG_GOES_UP, lower ) &&
           has_flag( ter_furn_flag::TFLAG_GOES_DOWN, upper );
}


void ccb::domains::maps::draw_line_ter( map &map_self,  const ter_id &type, const point_bub_ms &p1,
                                        const point_bub_ms &p2,
                                        const int z,
                                        bool avoid_creatures )
{
    draw_line( [&map_self, type, avoid_creatures, z]( const point_bub_ms & p ) {
        map_self.ter_set( tripoint_bub_ms( p, z ), type, avoid_creatures );
    }, p1, p2 );
}


void ccb::domains::maps::draw_line_furn( map &map_self,  const furn_id &type,
        const point_bub_ms &p1, const point_bub_ms &p2,
        const int z,
        bool avoid_creatures )
{
    draw_line( [&map_self, type, avoid_creatures, z]( const point_bub_ms & p ) {
        map_self.furn_set( tripoint_bub_ms( p, z ), type, avoid_creatures );
    }, p1, p2 );
}


void ccb::domains::maps::draw_fill_background( map &map_self,  const ter_id &type )
{
    // Need to explicitly set caches dirty - set_ter would do it before
    map_self.set_transparency_cache_dirty( map_self.abs_sub.z() );
    map_self.set_seen_cache_dirty( map_self.abs_sub.z() );
    map_self.set_outside_cache_dirty( map_self.abs_sub.z() );
    map_self.set_pathfinding_cache_dirty( map_self.abs_sub.z() );

    // Fill each submap rather than each tile
    for( int gridx = 0; gridx < map_self.getmapsize(); gridx++ ) {
        for( int gridy = 0; gridy < map_self.getmapsize(); gridy++ ) {
            submap *sm = map_self.get_submap_at_grid( point_rel_sm{gridx, gridy} );
            if( sm == nullptr ) {
                debugmsg( "Tried to fill background at (%d,%d) but the submap is not loaded", gridx, gridy );
                continue;
            }
            sm->set_all_ter( type, true );
        }
    }
}


void ccb::domains::maps::draw_fill_background( map &map_self,  ter_id( *f )() )
{
    ccb::domains::maps::draw_square_ter( map_self,  f, point_bub_ms::zero,
                                         point_bub_ms( SEEX * map_self.getmapsize() - 1,
                                                 SEEY * map_self.getmapsize() - 1 ) );
}

void ccb::domains::maps::draw_fill_background( map &map_self,  const weighted_int_list<ter_id> &f )
{
    ccb::domains::maps::draw_square_ter( map_self,  f, point_bub_ms::zero,
                                         point_bub_ms( SEEX * map_self.getmapsize() - 1,
                                                 SEEY * map_self.getmapsize() - 1 ) );
}


void ccb::domains::maps::draw_square_ter( map &map_self,  const ter_id &type,
        const point_bub_ms &p1, const point_bub_ms &p2,
        const int z,
        bool avoid_creatures )
{
    draw_square( [&map_self, type, avoid_creatures, z]( const point_bub_ms & p ) {
        map_self.ter_set( tripoint_bub_ms( p, z ), type, avoid_creatures );
    }, p1, p2 );
}


void ccb::domains::maps::draw_square_furn( map &map_self,  const furn_id &type,
        const point_bub_ms &p1, const point_bub_ms &p2,
        const int z,
        bool avoid_creatures )
{
    draw_square( [&map_self, type, avoid_creatures, z]( const point_bub_ms & p ) {
        map_self.furn_set( tripoint_bub_ms( p, z ), type, avoid_creatures );
    }, p1, p2 );
}


void ccb::domains::maps::draw_square_ter( map &map_self,  ter_id( *f )(), const point_bub_ms &p1,
        const point_bub_ms &p2,
        bool avoid_creatures )
{
    draw_square( [&map_self, f, avoid_creatures]( const point_bub_ms & p ) {
        map_self.ter_set( p, f(), avoid_creatures );
    }, p1, p2 );
}


void ccb::domains::maps::draw_square_ter( map &map_self,  const weighted_int_list<ter_id> &f,
        const point_bub_ms &p1,
        const point_bub_ms &p2, bool avoid_creatures )
{
    draw_square( [&map_self, f, avoid_creatures]( const point_bub_ms & p ) {
        const ter_id *tid = f.pick( ccb::sim::random::bits( map_self.world() ) );
        map_self.ter_set( p, tid != nullptr ? *tid : ter_str_id::NULL_ID(), avoid_creatures );
    }, p1, p2 );
}


void ccb::domains::maps::draw_rough_circle_ter( map &map_self,  const ter_id &type,
        const point_bub_ms &p, int rad )
{
    draw_rough_circle( [&map_self, type]( const point_bub_ms & q ) {
        map_self.ter_set( q, type );
    }, p, rad, map_self.world() );
}


void ccb::domains::maps::draw_rough_circle_furn( map &map_self,  const furn_id &type,
        const point_bub_ms &p, int rad )
{
    draw_rough_circle( [&map_self, type]( const point_bub_ms & q ) {
        if( !ccb::domains::maps::is_open_air( map_self,  tripoint_bub_ms( q, map_self.abs_sub.z() ) ) ) {
            map_self.furn_set( q, type );
        }
    }, p, rad, map_self.world() );
}


void ccb::domains::maps::draw_circle_ter( map &map_self,  const ter_id &type, const rl_vec2d &p,
        double rad )
{
    draw_circle( [&map_self, type]( const point_bub_ms & q ) {
        map_self.ter_set( q, type );
    }, p, rad );
}


void ccb::domains::maps::draw_circle_ter( map &map_self,  const ter_id &type, const point_bub_ms &p,
        int rad )
{
    draw_circle( [&map_self, type]( const point_bub_ms & q ) {
        map_self.ter_set( q, type );
    }, p, rad );
}


void ccb::domains::maps::draw_circle_furn( map &map_self,  const furn_id &type,
        const point_bub_ms &p, int rad )
{
    draw_circle( [&map_self, type]( const point_bub_ms & q ) {
        map_self.furn_set( q, type );
    }, p, rad );
}
