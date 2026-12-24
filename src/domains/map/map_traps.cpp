#include "map_internal.h"
#include "domains/map/map_lazy_z.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const efftype_id effect_gliding( "gliding" );
static const flag_id json_flag_AVATAR_ONLY( "AVATAR_ONLY" );
static const flag_id json_flag_PROXIMITY( "PROXIMITY" );
static const flag_id json_flag_UNDODGEABLE( "UNDODGEABLE" );


bool map::can_see_trap_at( const tripoint_bub_ms &p, const Character &c ) const
{
    return tr_at( p ).can_see( p, c );
}


const trap &map::tr_at( const tripoint_abs_ms &p ) const
{
    return tr_at( get_bub( p ) );
}


const trap &map::tr_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return tr_null.obj();
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get trap at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return tr_null.obj();
    }

    const trap_id &builtin_trap = current_submap->get_ter( l )->trap;
    if( builtin_trap != tr_null ) {
        return *builtin_trap;
    }

    return current_submap->get_trap( l ).obj();
}


partial_con *ccb::domains::maps::partial_con_at( map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return nullptr;
    }
    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get construction at %s but the submap is not loaded", l.to_string() );
        return nullptr;
    }
    auto it = current_submap->partial_constructions.find( tripoint_sm_ms( l, p.z() ) );
    if( it != current_submap->partial_constructions.end() ) {
        return &it->second;
    }
    return nullptr;
}


void ccb::domains::maps::partial_con_remove( map &map_self,  const tripoint_bub_ms &p )
{
    ccb::domains::maps::partial_con_remove_impl( map_self,  p );
    ccb::domains::maps::memory_cache_dec_set_dirty( map_self,  p, true );
    map_self.set_draw_points_cache_dirty();
    if( Character *const player_character = map_self.world() != nullptr ?
                                            map_self.world()->primary_avatar() : nullptr ) {
        if( player_character->sees( map_self, p ) ) {
            ccb::domains::character::memorize_clear_decoration(
                *player_character, map_self.get_abs( p ), "tr_" );
        }
    }
}


void ccb::domains::maps::partial_con_remove_no_vision_for_testing( map &map_self,
        const tripoint_bub_ms &p )
{
    ccb::domains::maps::partial_con_remove_impl( map_self,  p );
}


void ccb::domains::maps::partial_con_remove_impl( map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to remove construction at %s but the submap is not loaded", l.to_string() );
        return;
    }
    current_submap->partial_constructions.erase( tripoint_sm_ms( l, p.z() ) );
}


void ccb::domains::maps::partial_con_set( map &map_self,  const tripoint_bub_ms &p,
        const partial_con &con )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set construction at %s but the submap is not loaded", l.to_string() );
        return;
    }
    const auto inserted = current_submap->partial_constructions.emplace( tripoint_sm_ms( l, p.z() ),
                          con );
    if( !inserted.second ) {
        debugmsg( "set partial con on top of terrain which already has a partial con" );
    } else if( ccb::sim::WorldRuntime *const world = map_self.world() ) {
        if( inserted.first->second.uid <= 0 ) {
            inserted.first->second.uid = ccb::domains::game::assign_construction_uid( *world );
        } else {
            ccb::domains::game::observe_construction_uid( *world, inserted.first->second.uid );
        }
    }
    map_self.set_draw_points_cache_dirty();
}


void map::trap_set( const tripoint_bub_ms &p, const trap_id &type )
{
    if( !inbounds( p ) ) {
        return;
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
        debugmsg( "Tried to set trap at %s but the submap is not loaded", l.to_string() );
        return;
    }
    const ter_t &ter = current_submap->get_ter( l ).obj();
    if( ter.trap != tr_null ) {
        debugmsg( "set trap %s (%s) at %s on top of terrain %s (%s) which already has a "
                  "built-in trap", type.id().str(), type->name(), p.to_string(),
                  ter.id.str(), ter.name() );
        return;
    }

    ccb::domains::maps::memory_cache_dec_set_dirty( *this,  p, true );
    set_draw_points_cache_dirty();
    if( Character *const player_character = world() != nullptr ? world()->primary_avatar() : nullptr ) {
        if( player_character->sees( *this, p ) ) {
            ccb::domains::character::memorize_clear_decoration(
                *player_character, get_abs( p ), "tr_" );
        }
    }
    // If there was already a trap here, remove it.
    if( current_submap->get_trap( l ) != tr_null ) {
        remove_trap( p );
    }

    current_submap->set_trap( l, type );
    ccb::internal::map_split::visit_tile_views( *this, p, [&]( map & view,
    const tripoint_bub_ms & local ) {
        ccb::domains::maps::refresh_trap_cache( view,  local, tr_null, type );
    } );
}


void map::remove_trap( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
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
        debugmsg( "Tried to remove trap at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    trap_id tid = current_submap->get_trap( l );
    if( tid != tr_null ) {
        if( world() != nullptr && is_reality_bubble() ) {
            ccb::domains::maps::memory_cache_dec_set_dirty( *this,  p, true );
            set_draw_points_cache_dirty();
            if( Character *const player_character = world()->primary_avatar() ) {
                if( player_character->sees( *this, p ) ) {
                    ccb::domains::character::memorize_clear_decoration(
                        *player_character, get_abs( p ), "tr_" );
                }
                ccb::domains::character::add_known_trap( *player_character, p, tr_null.obj() );
            }
        }

        current_submap->set_trap( l, tr_null );
        const trap_id builtin = current_submap->get_ter( l )->trap;
        ccb::internal::map_split::visit_tile_views( *this, p, [&]( map & view,
        const tripoint_bub_ms & local ) {
            ccb::domains::maps::refresh_trap_cache( view,  local, tid, builtin );
        } );
        // If this tile is a phased terrain placeholder (PHASE_BACK), restore
        // the original terrain stored for this tile when removing the trap.
        if( ter( p )->has_flag( "PHASE_BACK" ) ) {
            if( ccb::domains::maps::has_original_terrain_at( *this,  p ) ) {
                const ter_id orig = ccb::domains::maps::get_original_terrain_at( *this,  p );
                ter_set( p, orig );
            } else {
                ter_set( p, ter( p ).obj().bash->ter_set );
            }
        }
    }
}


void ccb::domains::maps::refresh_trap_cache( map &map_self,  const tripoint_bub_ms &p,
        const trap_id &old_trap,
        const trap_id &new_trap )
{
    if( old_trap != tr_null && old_trap != new_trap ) {
        ccb::internal::map_split::update_tile_index( map_self.indices().traplocs[old_trap.to_i()], p,
                false );
    }
    if( new_trap != tr_null ) {
        ccb::internal::map_split::update_tile_index( map_self.indices().traplocs[new_trap.to_i()], p,
                true );
    }
    map_self.set_pathfinding_cache_dirty( p );
    ccb::domains::maps::memory_cache_dec_set_dirty( map_self,  p, true );
    map_self.set_draw_points_cache_dirty();
}


void ccb::domains::maps::clear_traps( map &map_self )
{
    for( submap *&smap : map_self.grid_view().raw_grid() ) {
        for( int x = 0; x < SEEX; x++ ) {
            for( int y = 0; y < SEEY; y++ ) {
                const point_sm_ms p( x, y );
                smap->set_trap( p, tr_null );
            }
        }
    }

    // Forget about all trap locations.
    for( auto &i : map_self.indices().traplocs ) {
        i.clear();
    }
}


const std::vector<tripoint_bub_ms> &ccb::domains::maps::trap_locations( const map &map_self,
        const trap_id &type )
{
    return map_self.indices().traplocs[type.to_i()];
}


bool Character::bypasses_ground_traps() const
{
    return body_state().in_vehicle || has_effect( effect_gliding );
}

void Character::notify_spotted_trap( const tripoint_bub_ms &trap_pos, const trap &tr )
{
    if( !ccb::domains::character::knows_trap( *this, trap_pos ) ) {
        add_msg_if_player( _( "You've spotted a %1$s!" ), tr.name() );
        ccb::domains::character::add_known_trap( *this, trap_pos, tr );
    }
}

void ccb::domains::maps::creature_on_trap( map &map_self, Creature &c, const bool may_avoid )
{
    // gliding or boarded in a vehicle means the player is above the trap
    // like a flying monster and can never trigger the trap.
    if( c.bypasses_ground_traps() ) {
        return;
    }

    tripoint_bub_ms pos = c.pos_bub();
    // proximity traps
    std::vector<tripoint_bub_ms> tr_proximity;
    // find proximity traps in adjacent tiles
    for( int x = pos.x() - 1; x <= pos.x() + 1; x++ ) {
        for( int y = pos.y() - 1; y <= pos.y() + 1; y++ ) {
            if( x == pos.x() && y == pos.y() ) {
                continue;
            }
            const tripoint_bub_ms loc{ x, y, pos.z()};
            const trap *trap_here = &map_self.tr_at( loc );
            if( trap_here->has_flag( json_flag_PROXIMITY ) ) {
                tr_proximity.push_back( loc );
            }
        }
    }
    // first trigger proximity traps
    for( tripoint_bub_ms &loc : tr_proximity ) {
        ccb::domains::maps::maybe_trigger_prox_trap( map_self,  loc, c, may_avoid );
    }
    // then traps we stepped on
    ccb::domains::maps::maybe_trigger_trap( map_self,  pos, c, may_avoid );
}



static void maybe_trigger_trap_impl( map &here, const tripoint_bub_ms &trap_pos,
                                     const tripoint_bub_ms &trigger_pos, Creature &c,
                                     const bool may_avoid )
{
    const trap &tr = here.tr_at( trap_pos );
    if( tr.is_null() ) {
        return;
    }

    //Don't trigger benign traps like cots and funnels
    if( tr.is_benign() ) {
        return;
    }

    if( tr.has_flag( json_flag_AVATAR_ONLY ) &&
        !( c.world() != nullptr &&
           ( c.world()->controls() != nullptr ?
             c.world()->controls()->controlled( c ) :
             c.world()->primary_avatar() == &c ) ) ) {
        return;
    }

    if( !tr.has_flag( json_flag_UNDODGEABLE ) && may_avoid && c.avoid_trap( trap_pos, tr ) ) {
        if( !tr.is_always_invisible() ) {
            c.notify_spotted_trap( trap_pos, tr );
        }
        return;
    }

    if( !tr.is_always_invisible() && tr.has_trigger_msg() ) {
        c.add_msg_player_or_npc( m_bad, tr.get_trigger_message_u(), tr.get_trigger_message_npc(),
                                 tr.name() );
    }
    tr.trigger( here, trigger_pos, c );
}

void ccb::domains::maps::maybe_trigger_prox_trap( map &map_self, const tripoint_bub_ms &pos,
        Creature &c,
        const bool may_avoid )
{
    maybe_trigger_trap_impl( map_self, pos, pos, c, may_avoid );
}

void ccb::domains::maps::maybe_trigger_trap( map &map_self, const tripoint_bub_ms &pos, Creature &c,
        const bool may_avoid )
{
    maybe_trigger_trap_impl( map_self, pos, c.pos_bub(), c, may_avoid );
}
