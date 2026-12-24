#include "map_internal.h"
#include "domains/map/map_lazy_z.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/character/player_control.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

#include <set>

#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/vehicles/vehicle.h"
static const damage_type_id damage_bash( "bash" );


bool ccb::domains::maps::has_floor( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.supports_zlevels() || p.z() < map_self.min_z() + 1 || p.z() > map_self.max_z() ) {
        return true;
    }
    if( !map_self.inbounds( p ) ) {
        return true;
    }
    return !map_self.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p ) &&
           !map_self.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER, p );
}


bool ccb::domains::maps::has_floor_or_water( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.supports_zlevels() || p.z() < map_self.min_z() + 1 || p.z() > map_self.max_z() ) {
        return true;
    }
    if( !map_self.inbounds( p ) ) {
        return true;
    }
    return !map_self.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p );
}


bool ccb::domains::maps::supports_above( const map &map_self,  const tripoint_bub_ms &p )
{
    const const_maptile tile = map_self.maptile_at( p );
    const ter_t &ter = tile.get_ter_t();
    if( ter.movecost == 0 ) {
        return true;
    }

    const furn_id &frn_id = tile.get_furn();
    if( frn_id != furn_str_id::NULL_ID() ) {
        const furn_t &frn = frn_id.obj();
        if( frn.movecost < 0 ) {
            return true;
        }
    }

    return map_self.veh_at( p ).has_value();
}


bool ccb::domains::maps::has_floor_or_support( const map &map_self,  const tripoint_bub_ms &p )
{
    const tripoint_bub_ms below( p.xy(), p.z() - 1 );
    return !ccb::domains::maps::valid_move( map_self,  p, below, false, true );
}


bool ccb::domains::maps::has_vehicle_floor( const map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.veh_at( p ).standing_part() ||
           map_self.veh_at( p ).part_with_feature( "BOARDABLE", false ) ||
           map_self.veh_at( p ).part_with_feature( "OBSTACLE", false );
}


void ccb::domains::maps::drop_everything( map &map_self,  const tripoint_bub_ms &p )
{
    // Creature has their own gravity check
    ccb::domains::maps::drop_creature( map_self,  p );

    // TODO: Should be more nuance here, only low density items/furniture should float on water etc
    if( !ccb::domains::maps::has_floor_or_water( map_self,  p ) ) {
        if( map_self.supports_zlevels() ) {
            ccb::domains::maps::materialize_deferred_at_bub( map_self, p + tripoint_rel_ms::below );
        }
        ccb::domains::maps::drop_furniture( map_self,  p );
        ccb::domains::maps::drop_items( map_self,  p );
        ccb::domains::maps::drop_vehicle( map_self,  p );
        ccb::domains::maps::drop_fields( map_self,  p );
    }
}


namespace
{

int drop_furniture_support_state( map &map_self, const tripoint_bub_ms &pt )
{
    if( ccb::domains::maps::has_floor_or_water( map_self, pt ) ) {
        return 3; // SS_FLOOR
    }
    const tripoint_bub_ms below_dest( pt.xy(), pt.z() - 1 );
    ccb::domains::maps::materialize_deferred_at_bub( map_self, below_dest );
    if( ccb::domains::maps::supports_above( map_self, below_dest ) ) {
        return 2; // SS_GOOD_SUPPORT
    }
    const furn_id &frn_id = map_self.furn( below_dest );
    if( frn_id != furn_str_id::NULL_ID() ) {
        const furn_t &frn = frn_id.obj();
        if( !frn.has_flag( ter_furn_flag::TFLAG_TINY ) &&
            !frn.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) ) {
            return 1; // SS_BAD_SUPPORT
        }
    }
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                        nullptr;
    if( creatures != nullptr && creatures->creature_at( below_dest ) != nullptr ) {
        return 4; // SS_CREATURE
    }
    return 0; // SS_NO_SUPPORT
}

int compute_dropped_furniture_weight( const furn_t &frn_obj )
{
    int weight = ( frn_obj.has_flag( ter_furn_flag::TFLAG_TINY ) ||
                   frn_obj.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) )
                 ? 5
                 : ( frn_obj.is_movable() ? frn_obj.move_str_req : 20 );
    if( frn_obj.has_flag( ter_furn_flag::TFLAG_ROUGH ) ||
        frn_obj.has_flag( ter_furn_flag::TFLAG_SHARP ) ) {
        weight += 5;
    }
    return weight;
}

void smash_creature_under_furniture( map &map_self, const tripoint_bub_ms &below,
                                     const std::string &furn_name, const int dmg )
{
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                        nullptr;
    Creature *critter = creatures != nullptr ? creatures->creature_at( below ) : nullptr;
    if( critter == nullptr ) {
        debugmsg( "drop_furniture couldn't find creature at %d,%d,%d",
                  below.x(), below.y(), below.z() );
        return;
    }
    critter->add_msg_player_or_npc( m_bad, _( "Falling %s hits you!" ),
                                    _( "Falling %s hits <npcname>" ), furn_name );
    if( !critter->has_multi_part_anatomy() ) {
        critter->apply_damage( nullptr, bodypart_id( "torso" ),
                               ccb::sim::random::range( map_self.world(), dmg, dmg * 2 ) );
        return;
    }
    critter->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_bash,
                          ccb::sim::random::range( map_self.world(), dmg / 3, dmg ), 0, 0.5f ) );
    critter->deal_damage( nullptr, bodypart_id( "head" ), damage_instance( damage_bash,
                          ccb::sim::random::range( map_self.world(), dmg / 3, dmg ), 0, 0.5f ) );
    critter->deal_damage( nullptr, bodypart_id( "leg_l" ), damage_instance( damage_bash,
                          ccb::sim::random::range( map_self.world(), dmg / 2, dmg ), 0, 0.4f ) );
    critter->deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_bash,
                          ccb::sim::random::range( map_self.world(), dmg / 2, dmg ), 0, 0.4f ) );
    critter->deal_damage( nullptr, bodypart_id( "arm_l" ), damage_instance( damage_bash,
                          ccb::sim::random::range( map_self.world(), dmg / 2, dmg ), 0, 0.4f ) );
    critter->deal_damage( nullptr, bodypart_id( "arm_r" ), damage_instance( damage_bash,
                          ccb::sim::random::range( map_self.world(), dmg / 2, dmg ), 0, 0.4f ) );
}

bool has_corner_diagonal_match( const map &map_self, const tripoint_bub_ms &diagonal,
                                const std::set<tripoint_bub_ms> &impassable_adjacent )
{
    if( impassable_adjacent.count( diagonal ) == 0 ) {
        return false;
    }
    int f = 0;
    for( const tripoint_bub_ms &l : map_self.points_in_radius( diagonal, 1 ) ) {
        if( impassable_adjacent.count( l ) != 0 ) {
            f++;
        }
        if( f > 2 ) {
            return true;
        }
    }
    return false;
}

bool furniture_supports_items( map &map_self, const tripoint_bub_ms &p )
{
    if( !map_self.has_furn( p ) ) {
        return false;
    }
    const furn_t &frn_obj = map_self.furn( p ).obj();
    if( frn_obj.has_flag( ter_furn_flag::TFLAG_NOITEM ) ) {
        return false;
    }
    return frn_obj.has_flag( ter_furn_flag::TFLAG_FLOATS_IN_AIR ) ||
           drop_furniture_support_state( map_self, p ) != 0;
}

std::vector<item> extract_falling_items( map &map_self, const tripoint_bub_ms &p )
{
    map_stack items = map_self.i_at( p );
    std::vector<item> falling;
    if( !furniture_supports_items( map_self, p ) ) {
        falling.reserve( items.size() );
        for( item &it : items ) {
            falling.push_back( std::move( it ) );
        }
        map_self.i_clear( p );
        return falling;
    }

    const furn_t &frn_obj = map_self.furn( p ).obj();
    const int max_count = items.count_limit();
    int kept_count = 0;
    units::volume kept_vol = 0_ml;
    for( map_stack::iterator it = items.begin(); it != items.end(); ) {
        const units::volume vol = it->volume();
        if( kept_count < max_count && kept_vol + vol <= frn_obj.max_volume ) {
            kept_count++;
            kept_vol += vol;
            ++it;
        } else {
            falling.push_back( std::move( *it ) );
            it = items.erase( it );
        }
    }
    return falling;
}

void bash_creature_with_falling_item( map &map_self, const item &dropped,
                                      const double velocity_at_impact,
                                      const double damage, Creature &creature_below )
{
    const float dodge_mod = creature_below.dodge_roll();
    const float hit_mod = velocity_at_impact / ( dodge_mod + 5 );
    int creature_hit_chance = ccb::sim::random::range( map_self.world(), 0, 100 );
    const double avoid_chance = hit_mod * occupied_tile_fraction( creature_below.get_size() );
    creature_hit_chance /= sqrt( avoid_chance );

    bodypart_id hit_part;
    if( creature_hit_chance < 15 ) {
        hit_part = creature_below.get_random_body_part_of_type( bp_type::head );
    } else if( creature_hit_chance < 30 ) {
        hit_part = creature_below.get_random_body_part_of_type( bp_type::torso );
    } else if( creature_hit_chance < 90 ) {
        hit_part = creature_below.get_random_body_part_of_type( bp_type::arm );
    } else if( creature_hit_chance < 100 ) {
        hit_part = creature_below.get_random_body_part_of_type( bp_type::leg );
    } else {
        add_msg_if_player_sees( map_self.world(), creature_below.pos_bub(),
                                _( "Falling %1$s misses %2$s!" ), dropped.tname(),
                                creature_below.disp_name() );
        return;
    }

    if( hit_part.is_valid() && creature_below.has_multi_part_anatomy() ) {
        const std::string msg = _( "Falling %1$s hits %2$s on the %3$s for %4$i damage!" );
        add_msg_if_player_sees( map_self.world(), creature_below.pos_bub(), msg,
                                dropped.tname(), creature_below.disp_name(), hit_part->accusative,
                                static_cast<int>( damage ) );
    } else {
        add_msg_if_player_sees( map_self.world(), creature_below.pos_bub(),
                                _( "Falling %1$s hits %2$s for %3$i damage!" ),
                                dropped.tname(), creature_below.disp_name(), static_cast<int>( damage ) );
    }
    creature_below.deal_damage( nullptr, hit_part, damage_instance( damage_bash, damage ) );
}

} // namespace

void ccb::domains::maps::drop_furniture( map &map_self,  const tripoint_bub_ms &p )
{
    const furn_id &frn = map_self.furn( p );
    if( frn == furn_str_id::NULL_ID() || frn->has_flag( ter_furn_flag::TFLAG_FLOATS_IN_AIR ) ) {
        return;
    }

    tripoint_bub_ms current( point_bub_ms( p.xy() ), p.z() + 1 );
    int last_state = 0;
    while( last_state == 0 ) {
        current.z()--;
        last_state = drop_furniture_support_state( map_self, current );
    }

    if( current == p ) {
        if( last_state != 3 ) {
            ccb::domains::maps::support_dirty( map_self, current );
        }
        return;
    }

    map_self.furn_set( p, furn_str_id::NULL_ID() );
    map_self.furn_set( current, frn, false, false, true );

    const furn_t &frn_obj = frn.obj();
    if( frn_obj.has_flag( ter_furn_flag::TFLAG_SEALED ) && map_self.has_items( p ) ) {
        map_stack old_items = map_self.i_at( p );
        map_stack new_items = map_self.i_at( current );
        for( const item &it : old_items ) {
            new_items.insert( it );
        }
        map_self.i_clear( p );
    }

    const int dmg = compute_dropped_furniture_weight( frn_obj ) * ( p.z() - current.z() );
    if( last_state == 3 ) {
        ccb::domains::maps::bash( map_self, current, dmg, false, false, true );
        ccb::domains::maps::bash( map_self, current, dmg, false, false, true );
    } else if( last_state == 1 || last_state == 2 ) {
        ccb::domains::maps::bash( map_self, current, dmg, false, false, false );
        const tripoint_bub_ms below{ current + tripoint::below };
        ccb::domains::maps::bash( map_self, below, dmg, false, false, false );
    } else if( last_state == 4 ) {
        ccb::domains::maps::bash( map_self, current, dmg, false, false, false );
        smash_creature_under_furniture( map_self, current + tripoint::below, frn_obj.name(), dmg );
        if( map_self.world() == nullptr || map_self.world()->creatures() == nullptr ||
            map_self.world()->creatures()->creature_at( current + tripoint::below ) == nullptr ) {
            return;
        }
    }

    ccb::domains::maps::support_dirty( map_self, current );
}


void ccb::domains::maps::drop_items( map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.has_items( p ) ) {
        return;
    }

    tripoint_bub_ms below( p );
    int max_height_fallen = 0;
    while( !ccb::domains::maps::has_floor_or_water( map_self,  below ) ) {
        below.z()--;
        ccb::domains::maps::materialize_deferred_at_bub( map_self, below );
        max_height_fallen++;
    }

    if( below == p ) {
        return;
    }

    std::vector<item> falling = extract_falling_items( map_self, p );
    if( falling.empty() ) {
        return;
    }

    float damage_total = 0.0f;
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                        nullptr;
    for( item &i : falling ) {
        const units::mass wt_dropped = i.weight();
        Creature *creature_below = creatures != nullptr ? creatures->creature_at( below ) : nullptr;
        double height_fallen = max_height_fallen;
        if( creature_below ) {
            height_fallen -= occupied_tile_fraction( creature_below->get_size() );
        }
        // in meters, assuming one z-level is ~2.5m.
        const double distance_to_fall = height_fallen * 2.5;
        const double gravity_acceleration_constant = 9.8;
        const double falling_time = sqrt( 2 * distance_to_fall / gravity_acceleration_constant );
        const double velocity_at_impact = gravity_acceleration_constant * falling_time;
        const double impact_energy = to_kilogram( wt_dropped ) * std::pow( velocity_at_impact, 2.0 ) / 2.0;
        const double damage = sqrt( impact_energy );
        damage_total += damage;

        map_self.add_item_or_charges( below, i );
        if( creature_below ) {
            bash_creature_with_falling_item( map_self, i, velocity_at_impact, damage, *creature_below );
        }

        const int chance = static_cast<int>( 200 * ccb::domains::items::resist( i, damage_bash,
                                             true ) / damage + 1 );
        if( ccb::sim::random::chance( map_self.world(), chance ) ) {
            ccb::domains::items::inc_damage( i );
        }
    }

    // Bash terrain, furniture and vehicles on tile below
    ccb::domains::maps::bash( map_self,  below, damage_total / 2 );
}


void ccb::domains::maps::drop_vehicle( map &map_self,  const tripoint_bub_ms &p )
{
    const optional_vpart_position vp = map_self.veh_at( p );
    if( !vp ) {
        return;
    }
    vp->vehicle().is_falling = true;
    map_self.set_seen_cache_dirty( p );
}


void ccb::domains::maps::drop_fields( map &map_self,  const tripoint_bub_ms &p )
{
    field &fld = map_self.field_at( p );
    if( fld.field_count() == 0 ) {
        return;
    }

    const tripoint_bub_ms below = p + tripoint::below;
    if( map_self.supports_zlevels() ) {
        ccb::domains::maps::materialize_deferred_at_bub( map_self, below );
    }
    for( const auto &iter : fld ) {
        const field_entry &entry = iter.second;
        // For now only drop cosmetic fields, which don't warrant per-turn check
        // Active fields "drop themselves"
        if( entry.get_field_type()->accelerated_decay ) {
            map_self.add_field( below, entry.get_field_type(), entry.get_field_intensity(),
                                entry.get_field_age() );
            map_self.remove_field( p, entry.get_field_type() );
        }
    }
}


void ccb::domains::maps::support_dirty( map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.supports_zlevels() || !map_self.inbounds( p ) ) {
        return;
    }
    ccb::sim::WorldRuntime *const rt = map_self.world();
    const ccb::sim::session::IMpSessionHooks *const hooks = rt != nullptr ? rt->mp_hooks() : nullptr;
    if( hooks != nullptr && hooks->has_regions( *rt ) && map_self.has_loaded_submap( p ) ) {
        const tripoint_abs_ms absolute = map_self.get_abs( p );
        const tripoint_abs_sm sm_pos = project_to<coords::sm>( absolute );
        map *const primary = rt->primary_map();
        const map *const owner = primary != nullptr ?
                                 hooks->loaded_map_at_sm(
                                     *rt, *primary,
                                     ccb::protocol::world_coord{ sm_pos.x(), sm_pos.y(), sm_pos.z() } ) :
                                 nullptr;
        if( owner && owner->unsafe_get_submap_at( owner->get_bub( absolute ) ) ==
            map_self.unsafe_get_submap_at( p ) ) {
            hooks->insert_pending_support(
                *rt, ccb::protocol::world_coord{ absolute.x(), absolute.y(), absolute.z() } );
            return;
        }
    }
    map_self.support_cache_dirty.insert( p );
}


void ccb::domains::maps::process_falling( map &map_self )
{
    CATA_PROFILE_SCOPE();
    if( !map_self.supports_zlevels() ) {
        map_self.support_cache_dirty.clear();
        return;
    }

    ccb::sim::WorldRuntime *const rt = map_self.world();
    const ccb::sim::session::IMpSessionHooks *const hooks = rt != nullptr ? rt->mp_hooks() : nullptr;
    if( hooks != nullptr && map_self.is_reality_bubble() && hooks->has_regions( *rt ) ) {
        // Local queues can contain work scheduled just before a view joined.
        // Collect all due cells before dropping anything. A drop can enqueue
        // another cell for the next pass.
        std::set<tripoint_abs_ms> due;
        for( const ccb::protocol::world_coord &coord : hooks->take_pending_support( *rt ) ) {
            due.insert( tripoint_abs_ms( coord.x, coord.y, coord.z ) );
        }
        hooks->visit_resident_maps( *rt, map_self, [&]( map & view ) {
            for( const tripoint_bub_ms &p : view.support_cache_dirty ) {
                due.insert( view.get_abs( p ) );
            }
            view.support_cache_dirty.clear();
        } );
        for( const tripoint_abs_ms &absolute : due ) {
            const tripoint_abs_sm sm_pos = project_to<coords::sm>( absolute );
            map *const owner = hooks->loaded_map_at_sm(
                                   *rt, map_self,
                                   ccb::protocol::world_coord{ sm_pos.x(), sm_pos.y(), sm_pos.z() } );
            if( !owner ) {
                continue;
            }
            std::optional<swap_map> context;
            if( owner != ( &map_self ) ) {
                context.emplace( *owner );
            }
            const tripoint_bub_ms p = owner->get_bub( absolute );
            ccb::domains::maps::build_floor_cache( *( owner ),  p.z() );
            ccb::domains::maps::drop_everything( *( owner ),  p );
        }
        return;
    }

    if( !map_self.support_cache_dirty.empty() ) {
        add_msg_debug( debugmode::DF_MAP, "Checking %d tiles for falling objects",
                       map_self.support_cache_dirty.size() );
        // We want the cache to stay constant, but falling can change it
        std::set<tripoint_bub_ms> last_cache = std::move( map_self.support_cache_dirty );
        map_self.support_cache_dirty.clear();
        for( const tripoint_bub_ms &p : last_cache ) {
            if( map_self.inbounds( p ) ) {
                ccb::domains::maps::drop_everything( map_self,  p );
            }
        }
    }
}


bool ccb::domains::maps::is_cornerfloor( const map &map_self,  const tripoint_bub_ms &p )
{
    if( map_self.impassable( p ) ) {
        return false;
    }
    std::set<tripoint_bub_ms> impassable_adjacent;
    for( const tripoint_bub_ms &pt : map_self.points_in_radius( p, 1 ) ) {
        if( map_self.impassable( pt ) ) {
            impassable_adjacent.insert( pt );
        }
    }
    if( impassable_adjacent.empty() ) {
        return false;
    }
    //to check if a floor is a corner we first search if any of its diagonal adjacent points is impassable
    const std::set<tripoint_bub_ms> diagonals = {
        p + tripoint::north_east, p + tripoint::north_west,
        p + tripoint::south_east, p + tripoint::south_west
    };
    for( const tripoint_bub_ms &impassable_diagonal : diagonals ) {
        if( has_corner_diagonal_match( map_self, impassable_diagonal, impassable_adjacent ) ) {
            return true;
        }
    }
    return false;
}
