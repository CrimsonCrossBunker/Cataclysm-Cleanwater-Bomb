#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/character_attire.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/dialogue/dialogue.h"
#include "domains/npc/faction.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/worldgen/weather.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/game/sim_world.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_riding( "riding" );
static const npc_class_id NC_HALLU( "NC_HALLU" );

static bool can_place_monster( const ccb::sim::WorldRuntime &wr, const monster &mon,
                               const tripoint_bub_ms &p )
{
    creature_tracker &creatures = *wr.creatures();
    if( const monster *const critter = creatures.creature_at<monster>( p ) ) {
        // creature_tracker handles this. The hallucination monster will simply vanish
        if( !critter->is_hallucination() ) {
            return false;
        }
    }
    if( const Character *rider = creatures.creature_at<Character>( p );
        rider && ( !mon.has_effect( effect_ridden ) || !rider->has_effect( effect_riding ) ||
                   mon.mounted_player_id != rider->getID() ) ) {
        return false;
    }
    map &here = wr.current_map();
    return mon.will_move_to( &here, p ) && mon.know_danger_at( &here, p );
}

static bool can_place_monster( const ccb::sim::WorldRuntime &wr, const monster &mon, map *here,
                               const tripoint_bub_ms &p )
{
    const tripoint_abs_ms pos = here->get_abs( p );
    creature_tracker &creatures = *wr.creatures();
    if( const monster *const critter = creatures.creature_at<monster>( pos ) ) {
        // creature_tracker handles this. The hallucination monster will simply vanish
        if( !critter->is_hallucination() ) {
            return false;
        }
    }
    if( const Character *rider = creatures.creature_at<Character>( pos );
        rider && ( !mon.has_effect( effect_ridden ) || !rider->has_effect( effect_riding ) ||
                   mon.mounted_player_id != rider->getID() ) ) {
        return false;
    }
    return mon.will_move_to( here, p ) && mon.know_danger_at( here, p );
}

static bool can_place_npc( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    creature_tracker &creatures = *wr.creatures();
    if( const monster *const critter = creatures.creature_at<monster>( p ) ) {
        // creature_tracker handles this. The hallucination monster will simply vanish
        if( !critter->is_hallucination() ) {
            return false;
        }
    }
    if( creatures.creature_at<Character>( p ) ) {
        return false;
    }
    return !ccb::domains::game::is_dangerous_tile( wr, p );
}

static std::optional<tripoint_bub_ms> choose_where_to_place_monster(
    const ccb::sim::WorldRuntime &wr, const monster &mon,
    const tripoint_range<tripoint_bub_ms> &range )
{
    return random_point( &wr, range, [&]( const tripoint_bub_ms & p ) {
        return can_place_monster( wr, mon, p );
    } );
}

static std::optional<tripoint_bub_ms> choose_where_to_place_monster(
    const ccb::sim::WorldRuntime &wr, const monster &mon, map *here,
    const tripoint_range<tripoint_bub_ms> &range )
{
    return random_point( &wr, range, [&]( const tripoint_bub_ms & p ) {
        return can_place_monster( wr, mon, here, p );
    } );
}

namespace ccb::domains::game
{

monster *place_critter_at( ccb::sim::WorldRuntime &wr, const mtype_id &id,
                           const tripoint_bub_ms &p )
{
    return place_critter_around( wr, id, p, 0 );
}

monster *place_critter_at( ccb::sim::WorldRuntime &wr, const shared_ptr_fast<monster> &mon,
                           const tripoint_bub_ms &p )
{
    return place_critter_around( wr, mon, p, 0 );
}

monster *place_critter_around( ccb::sim::WorldRuntime &wr, const mtype_id &id,
                               const tripoint_bub_ms &center, const int radius )
{
    // TODO: change this into an assert, it must never happen.
    if( id.is_null() ) {
        return nullptr;
    }
    shared_ptr_fast<monster> mon = make_shared_fast<monster>( id );
    mon->bind_world( &wr );
    mon->ammo = mon->type->starting_ammo;
    monster *const placed =
        place_critter_around( wr, mon, center, radius );
    if( placed != nullptr ) {
        ccb::sim::scripting::domain_script_port( &wr ).dispatch_native_monster_spawn(
            *placed, "placement" );
    }
    return placed;
}

monster *place_critter_around( ccb::sim::WorldRuntime &wr, const shared_ptr_fast<monster> &mon,
                               const tripoint_bub_ms &center, const int radius, bool forced )
{
    mon->bind_world( &wr );
    map &here = wr.current_map();

    std::optional<tripoint_bub_ms> where;
    if( forced || can_place_monster( wr, *mon, center ) ) {
        where = center;
    }

    // This loop ensures the monster is placed as close to the center as possible,
    // but all places that equally far from the center have the same probability.
    for( int r = 1; r <= radius && !where; ++r ) {
        where = choose_where_to_place_monster( wr, *mon, here.points_in_radius( center, r ) );
    }

    if( !where ) {
        return nullptr;
    }
    mon->spawn( *where );
    if( ccb::internal::game_split::sim_world_ref( wr ).critter_tracker->add( mon ) ) {
        mon->gravity_check();
        ccb::domains::creatures::initialize_weather_exposure( *mon );
        return mon.get();
    }
    return nullptr;
}

monster *place_critter_within( ccb::sim::WorldRuntime &wr, const mtype_id &id,
                               const tripoint_range<tripoint_bub_ms> &range )
{
    // TODO: change this into an assert, it must never happen.
    if( id.is_null() ) {
        return nullptr;
    }
    shared_ptr_fast<monster> mon = make_shared_fast<monster>( id );
    mon->bind_world( &wr );
    mon->ammo = mon->type->starting_ammo;
    monster *const placed = place_critter_within( wr, mon, range );
    if( placed != nullptr ) {
        ccb::sim::scripting::domain_script_port( &wr ).dispatch_native_monster_spawn(
            *placed, "placement" );
    }
    return placed;
}

monster *place_critter_within( ccb::sim::WorldRuntime &wr, const shared_ptr_fast<monster> &mon,
                               const tripoint_range<tripoint_bub_ms> &range )
{
    mon->bind_world( &wr );
    const std::optional<tripoint_bub_ms> where = choose_where_to_place_monster( wr, *mon,
        range );
    if( !where ) {
        return nullptr;
    }
    mon->spawn( *where );
    if( ccb::internal::game_split::sim_world_ref( wr ).critter_tracker->add( mon ) ) {
        mon->gravity_check();
        ccb::domains::creatures::initialize_weather_exposure( *mon );
        return mon.get();
    }
    return nullptr;
}

monster *place_critter_at_or_within( ccb::sim::WorldRuntime &wr,
                                     const shared_ptr_fast<monster> &mon, map *here,
                                     const tripoint_bub_ms &center,
                                     const tripoint_range<tripoint_bub_ms> &range )
{
    mon->bind_world( &wr );
    tripoint_range<tripoint_bub_ms> center_range = points_in_radius( center, 0 );

    std::optional<tripoint_bub_ms> where = choose_where_to_place_monster( wr, *mon, here,
        center_range );

    if( !where ) {
        where = choose_where_to_place_monster( wr, *mon, here, range );
    }

    if( !where ) {
        return nullptr;
    }
    mon->spawn( here->get_abs( where.value() ) );
    if( ccb::internal::game_split::sim_world_ref( wr ).critter_tracker->add( mon ) ) {
        mon->gravity_check();
        ccb::sim::scripting::domain_script_port( &wr ).dispatch_native_monster_spawn(
            *mon, "mapgen" );
        return mon.get();
    }
    return nullptr;
}

size_t num_creatures( const ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    // Plus one for the player.
    return sw.critter_tracker->size() + sw.critter_tracker->active_npc.size() + 1;
}

bool update_zombie_pos( ccb::sim::WorldRuntime &wr, const monster &critter,
                        const tripoint_abs_ms &old_pos, const tripoint_abs_ms &new_pos )
{
    return ccb::internal::game_split::sim_world_ref( wr ).critter_tracker->update_pos( critter,
            old_pos, new_pos );
}

void remove_zombie( ccb::sim::WorldRuntime &wr, const monster &critter )
{
    ccb::internal::game_split::sim_world_ref( wr ).critter_tracker->remove( critter );
}

void clear_zombies( ccb::sim::WorldRuntime &wr )
{
    ccb::internal::game_split::sim_world_ref( wr ).critter_tracker->clear();
}

bool find_nearby_spawn_point( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &target,
                              const mtype_id &mt, int min_radius, int max_radius,
                              tripoint_bub_ms &point, bool outdoor_only, bool indoor_only,
                              bool open_air_allowed )
{
    map &here = wr.current_map();

    tripoint_bub_ms target_point;
    //find a legal outdoor place to spawn based on the specified radius,
    //we just try a bunch of random points and use the first one that works, it none do then no spawn
    monster cand( mt->id );
    cand.bind_world( &wr );
    for( int attempts = 0; attempts < 75; attempts++ ) {
        target_point = target + tripoint( ccb::sim::random::range( here.world(),  -max_radius, max_radius ),
                                          ccb::sim::random::range( here.world(),  -max_radius, max_radius ), 0 );
        if( can_place_monster( wr, cand, target_point ) &&
            ( open_air_allowed || ccb::domains::maps::has_floor_or_water( here,  target_point ) ) &&
            ( !outdoor_only || here.is_outside( target_point ) ) &&
            ( !indoor_only || !here.is_outside( target_point ) ) &&
            rl_dist( target_point, target ) >= min_radius ) {
            point = target_point;
            return true;
        }
    }
    return false;
}

bool find_nearby_spawn_point( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &target,
                              int min_radius, int max_radius, tripoint_bub_ms &point,
                              bool outdoor_only, bool indoor_only, bool open_air_allowed )
{
    map &here = wr.current_map();

    tripoint_bub_ms target_point;
    //find a legal outdoor place to spawn based on the specified radius,
    //we just try a bunch of random points and use the first one that works, it none do then no spawn
    for( int attempts = 0; attempts < 75; attempts++ ) {
        target_point = target + tripoint( ccb::sim::random::range( here.world(),  -max_radius, max_radius ),
                                          ccb::sim::random::range( here.world(),  -max_radius, max_radius ), 0 );
        if( can_place_npc( wr, target_point ) &&
            ( open_air_allowed || ccb::domains::maps::has_floor_or_water( here,  target_point ) ) &&
            ( !outdoor_only || here.is_outside( target_point ) ) &&
            ( !indoor_only || !here.is_outside( target_point ) ) &&
            rl_dist( target_point, target ) >= min_radius ) {
            point = target_point;
            return true;
        }
    }
    return false;
}

/**
 * Attempts to spawn a hallucination at given location.
 * Returns false if the hallucination couldn't be spawned for whatever reason, such as
 * a monster already in the target square.
 * @return Whether or not a hallucination was successfully spawned.
 */
bool spawn_hallucination( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    map &here = wr.current_map();
    overmapbuffer &omb = *wr.overmaps();

    //Don't spawn hallucinations on open air
    if( here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p ) ) {
        return false;
    }

    if( ccb::sim::random::chance( here.world(),  100 ) ) {
        shared_ptr_fast<npc> tmp = make_shared_fast<npc>();
        tmp->bind_world( &wr );
        tmp->normalize();
        tmp->randomize( NC_HALLU );
        tmp->spawn_at_precise( here.get_abs( p ) );
        if( !wr.creatures()->creature_at( p, true ) ) {
            omb.insert_npc( tmp );
            load_npcs( wr );
            ccb::sim::scripting::domain_script_port( &wr ).dispatch_native_npc_spawn(
                *tmp, "hallucination" );
            return true;
        } else {
            return false;
        }
    }

    mtype_id hallu = MonsterGenerator::generator().get_valid_hallucination();

    // If there's 'spawns' exist for player's current location, then
    // spawn random hallucination monster from 'spawns'-dependent monster group (90% chance)
    // or a completely random hallucination monster (10% chance)
    const oter_id &terrain_type = omb.ter( wr.player().pos_abs_omt() );
    const overmap_static_spawns &spawns = terrain_type->get_static_spawns();
    if( !spawns.group.is_null() && !ccb::sim::random::chance( here.world(),  9 ) ) {
        hallu = MonsterGroupManager::GetRandomMonsterFromGroup( spawns.group, here.world() );
    }

    return spawn_hallucination( wr, p, hallu, std::nullopt );
}
/**
 * Attempts to spawn a hallucination at given location.
 * Returns false if the hallucination couldn't be spawned for whatever reason, such as
 * a monster already in the target square.
 * @return Whether or not a hallucination was successfully spawned.
 */
bool spawn_hallucination( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                          const mtype_id &mt, std::optional<time_duration> lifespan )
{
    //Don't spawn hallucinations on open air
    if( wr.current_map().has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p ) ) {
        return false;
    }

    const shared_ptr_fast<monster> phantasm = make_shared_fast<monster>( mt );
    phantasm->bind_world( &wr );
    phantasm->hallucination = true;
    phantasm->spawn( p );
    if( lifespan.has_value() ) {
        phantasm->set_summon_time( lifespan.value() );
    }
    //Don't attempt to place phantasms inside of other creatures
    if( !wr.creatures()->creature_at( phantasm->pos_bub(), true ) ) {
        if( ccb::internal::game_split::sim_world_ref( wr ).critter_tracker->add( phantasm ) ) {
            ccb::sim::scripting::domain_script_port( &wr ).dispatch_native_monster_spawn(
                *phantasm, "hallucination" );
            return true;
        }
        return false;
    } else {
        return false;
    }
}
void despawn_monster( ccb::sim::WorldRuntime &wr, monster &critter )
{
    critter.on_unload();
    // hallucinations aren't stored, they come and go as they like
    if( !critter.is_hallucination() ) {
        // despawn_monster saves a copy of the monster in the overmap, so
        // this must be called after on_unload (which updates state)
        wr.overmaps()->despawn_monster( critter );
    }
    remove_zombie( wr, critter );
    // simulate it being dead so further processing of it (e.g. in monmove) will yield
    critter.set_hp( 0 );
}

void despawn_nonlocal_monsters( ccb::sim::WorldRuntime &wr )
{
    map &here = wr.current_map();
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool has_regions = hooks != nullptr && hooks->has_regions( wr );

    for( monster &critter : all_monsters( wr ) ) {
        if( has_regions ) {
            const tripoint_abs_sm sm_pos = critter.pos_abs_sm();
            if( hooks->loaded_map_at_sm(
                    wr, here,
                    ccb::protocol::world_coord{ sm_pos.x(), sm_pos.y(), sm_pos.z() } ) ) {
                continue;
            }
        }
        const tripoint_bub_ms pos = critter.pos_bub( here );

        if( pos.x() < 0 - MAPSIZE_X / 6 ||
            pos.y() < 0 - MAPSIZE_Y / 6 ||
            pos.x() > ( MAPSIZE_X * 7 ) / 6 ||
            pos.y() > ( MAPSIZE_Y * 7 ) / 6 ) {
            despawn_monster( wr, critter );
        }
    }
}

void shift_monsters( ccb::sim::WorldRuntime &wr, const tripoint_rel_sm &shift )
{
    if( shift == tripoint_rel_sm::zero ) {
        return;
    }
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool has_regions = hooks != nullptr && hooks->has_regions( wr );
    for( monster &critter : all_monsters( wr ) ) {
        if( shift.xy() != point_rel_sm::zero ) {
            critter.shift( shift.xy() );
        }

        const tripoint_abs_sm sm_pos = critter.pos_abs_sm();
        if( sw.m.inbounds( critter.pos_abs() ) ||
            ( has_regions &&
              hooks->loaded_map_at_sm(
                  wr, sw.m,
                  ccb::protocol::world_coord{ sm_pos.x(), sm_pos.y(), sm_pos.z() } ) ) ) {
            // We're inbounds, so don't despawn after all.
            continue;
        }
        // The critter is now outside of the reality bubble; it must be saved and removed.
        despawn_monster( wr, critter );
    }
}

} // namespace ccb::domains::game
