#include "domains/game/world_ops.h"
#include "domains/game/world_ops_internal.h"

#include "cata_assert.h"
#include "game.h"
#include "overmapbuffer.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::game
{

namespace detail
{

::game &require_host( ccb::sim::WorldRuntime &wr )
{
    ::game *const host = wr.legacy_host_game();
    cata_assert( host != nullptr );
    return *host;
}

const ::game &require_const_host( const ccb::sim::WorldRuntime &wr )
{
    const ::game *const host = wr.legacy_host_game();
    cata_assert( host != nullptr );
    return *host;
}

} // namespace detail

using detail::require_const_host;
using detail::require_host;

::game *legacy_host( ccb::sim::WorldRuntime &wr ) noexcept
{
    return wr.legacy_host_game();
}

const ::game *legacy_host( const ccb::sim::WorldRuntime &wr ) noexcept
{
    return wr.legacy_host_game();
}

unsigned int get_seed( const ccb::sim::WorldRuntime &wr )
{
    return require_const_host( wr ).get_seed();
}

void set_seed( ccb::sim::WorldRuntime &wr, const unsigned int s )
{
    require_host( wr ).set_seed( s );
}

dimension_id get_dimension_prefix( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).get_dimension_prefix();
}

void set_npcs_dirty( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).set_npcs_dirty();
}

void set_critter_died( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).set_critter_died();
}

character_id assign_npc_id( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).assign_npc_id();
}

void observe_npc_id( ccb::sim::WorldRuntime &wr, const character_id id )
{
    require_host( wr ).observe_npc_id( id );
}

int assign_mission_id( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).assign_mission_id();
}

std::int64_t assign_item_uid( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).assign_item_uid();
}

std::int64_t assign_monster_uid( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).assign_monster_uid();
}

void observe_monster_uid( ccb::sim::WorldRuntime &wr, const std::int64_t uid )
{
    require_host( wr ).observe_monster_uid( uid );
}

std::int64_t assign_vehicle_uid( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).assign_vehicle_uid();
}

void observe_vehicle_uid( ccb::sim::WorldRuntime &wr, const std::int64_t uid )
{
    require_host( wr ).observe_vehicle_uid( uid );
}

std::int64_t assign_construction_uid( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).assign_construction_uid();
}

void observe_construction_uid( ccb::sim::WorldRuntime &wr, const std::int64_t uid )
{
    require_host( wr ).observe_construction_uid( uid );
}

void bind_local_player_control( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).bind_local_player_control();
}

bool setup( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).setup();
}

bool load( ccb::sim::WorldRuntime &wr, const std::string &world )
{
    return require_host( wr ).load( world );
}

bool load( ccb::sim::WorldRuntime &wr, const save_t &name )
{
    return host_access::load( require_host( wr ), name );
}

void load_map( ccb::sim::WorldRuntime &wr, const tripoint_abs_sm &pos_sm,
               const bool pump_events )
{
    require_host( wr ).load_map( pos_sm, pump_events );
}

bool save( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).save();
}

void quicksave( ccb::sim::WorldRuntime &wr, const bool automatic )
{
    require_host( wr ).quicksave( automatic );
}

bool save_factions_missions_npcs( ccb::sim::WorldRuntime &wr )
{
    return host_access::save_factions_missions_npcs( require_host( wr ) );
}

bool save_maps( ccb::sim::WorldRuntime &wr )
{
    return host_access::save_maps( require_host( wr ) );
}

bool save_achievements( ccb::sim::WorldRuntime &wr )
{
    return host_access::save_achievements( require_host( wr ) );
}

void write_memorial_file( ccb::sim::WorldRuntime &wr, std::string last_words )
{
    require_host( wr ).write_memorial_file( std::move( last_words ) );
}

void move_save_to_graveyard( ccb::sim::WorldRuntime &wr )
{
    host_access::move_save_to_graveyard( require_host( wr ) );
}

std::vector<std::string> list_active_saves( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).list_active_saves();
}

void ensure_dimension_rollback_snapshot( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).ensure_dimension_rollback_snapshot();
}

overmap &get_cur_om( const ccb::sim::WorldRuntime &wr )
{
    return require_const_host( wr ).get_cur_om();
}

bool overmap_only_auto_travel( const ccb::sim::WorldRuntime &wr )
{
    return require_const_host( wr ).overmap_data.overmap_only_auto_travel;
}

bool overmap_distance_limit_line( const ccb::sim::WorldRuntime &wr, const tripoint_abs_omt &omp )
{
    const ::game &host = require_const_host( wr );
    return wr.overmaps()->distance_limit_line( host.overmap_data.distance,
            host.overmap_data.origin_pos, omp );
}

void update_overmap_seen( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).update_overmap_seen();
}

point_rel_sm update_map( ccb::sim::WorldRuntime &wr, Character &p, const bool z_level_changed )
{
    return require_host( wr ).update_map( p, z_level_changed );
}

point_rel_sm update_map( ccb::sim::WorldRuntime &wr, int &x, int &y, const bool z_level_changed )
{
    return require_host( wr ).update_map( x, y, z_level_changed );
}

bool is_empty( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    return require_host( wr ).is_empty( p );
}

bool is_empty( ccb::sim::WorldRuntime &wr, map *here, const tripoint_abs_ms &p )
{
    return require_host( wr ).is_empty( here, p );
}

bool is_sheltered( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    return require_host( wr ).is_sheltered( p );
}

bool is_sheltered( ccb::sim::WorldRuntime &wr, map *here, const tripoint_bub_ms &p )
{
    return require_host( wr ).is_sheltered( here, p );
}

bool is_in_sunlight( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    return require_host( wr ).is_in_sunlight( p );
}

bool is_in_sunlight( ccb::sim::WorldRuntime &wr, map *here, const tripoint_bub_ms &p )
{
    return require_host( wr ).is_in_sunlight( here, p );
}

float natural_light_level( const ccb::sim::WorldRuntime &wr, const int zlev )
{
    return require_const_host( wr ).natural_light_level( zlev );
}

unsigned char light_level( const ccb::sim::WorldRuntime &wr, const int zlev )
{
    return require_const_host( wr ).light_level( zlev );
}

void reset_light_level( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).reset_light_level();
}

bool check_zone( const ccb::sim::WorldRuntime &wr, const zone_type_id &type,
                 const tripoint_bub_ms &where )
{
    return require_const_host( wr ).check_zone( type, where );
}

void cleanup_dead( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).cleanup_dead();
}

bool swap_critters( ccb::sim::WorldRuntime &wr, Creature &a, Creature &b )
{
    return require_host( wr ).swap_critters( a, b );
}

bool fling_creature( ccb::sim::WorldRuntime &wr, Creature *c, const units::angle &dir,
                     const float flvel, const bool controlled, const bool intentional )
{
    return require_host( wr ).fling_creature( c, dir, flvel, controlled, intentional );
}

void knockback( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &s,
                const tripoint_bub_ms &t, const int force, const int stun, const int dam_mult )
{
    require_host( wr ).knockback( s, t, force, stun, dam_mult );
}

void knockback( ccb::sim::WorldRuntime &wr, std::vector<tripoint_bub_ms> &traj,
                const int stun, const int dam_mult )
{
    require_host( wr ).knockback( traj, stun, dam_mult );
}

void mon_info_update( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).mon_info_update();
}

void despawn_monster( ccb::sim::WorldRuntime &wr, monster &critter )
{
    require_host( wr ).despawn_monster( critter );
}

void despawn_nonlocal_monsters( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).despawn_nonlocal_monsters();
}

void unload_creatures_outside_resident_maps( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).unload_creatures_outside_resident_maps();
}

monster *place_critter_at( ccb::sim::WorldRuntime &wr, const mtype_id &id,
                           const tripoint_bub_ms &p )
{
    return require_host( wr ).place_critter_at( id, p );
}

monster *place_critter_at( ccb::sim::WorldRuntime &wr, const shared_ptr_fast<monster> &mon,
                           const tripoint_bub_ms &p )
{
    return require_host( wr ).place_critter_at( mon, p );
}

monster *place_critter_around( ccb::sim::WorldRuntime &wr, const mtype_id &id,
                               const tripoint_bub_ms &center, const int radius )
{
    return require_host( wr ).place_critter_around( id, center, radius );
}

monster *place_critter_around( ccb::sim::WorldRuntime &wr, const shared_ptr_fast<monster> &mon,
                               const tripoint_bub_ms &center, const int radius, const bool forced )
{
    return require_host( wr ).place_critter_around( mon, center, radius, forced );
}

monster *place_critter_within( ccb::sim::WorldRuntime &wr, const mtype_id &id,
                               const tripoint_range<tripoint_bub_ms> &range )
{
    return require_host( wr ).place_critter_within( id, range );
}

monster *place_critter_within( ccb::sim::WorldRuntime &wr, const shared_ptr_fast<monster> &mon,
                               const tripoint_range<tripoint_bub_ms> &range )
{
    return require_host( wr ).place_critter_within( mon, range );
}

monster *place_critter_at_or_within( ccb::sim::WorldRuntime &wr,
                                     const shared_ptr_fast<monster> &mon, map *here,
                                     const tripoint_bub_ms &center,
                                     const tripoint_range<tripoint_bub_ms> &range )
{
    return require_host( wr ).place_critter_at_or_within( mon, here, center, range );
}

bool spawn_hallucination( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    return require_host( wr ).spawn_hallucination( p );
}

bool spawn_hallucination( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                          const mtype_id &mt, const std::optional<time_duration> lifespan )
{
    return require_host( wr ).spawn_hallucination( p, mt, lifespan );
}

bool spawn_npc( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                const string_id<npc_template> &npc_class, std::string &unique_id,
                std::vector<trait_id> &traits, const std::optional<time_duration> lifespan )
{
    return require_host( wr ).spawn_npc( p, npc_class, unique_id, traits, lifespan );
}

bool find_nearby_spawn_point( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &target,
                              const mtype_id &mt, const int min_radius, const int max_radius,
                              tripoint_bub_ms &point, const bool outdoor_only,
                              const bool indoor_only, const bool open_air_allowed )
{
    return require_host( wr ).find_nearby_spawn_point( target, mt, min_radius, max_radius,
            point, outdoor_only, indoor_only, open_air_allowed );
}

bool find_nearby_spawn_point( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &target,
                              const int min_radius, const int max_radius,
                              tripoint_bub_ms &point, const bool outdoor_only,
                              const bool indoor_only, const bool open_air_allowed )
{
    return require_host( wr ).find_nearby_spawn_point( target, min_radius, max_radius,
            point, outdoor_only, indoor_only, open_air_allowed );
}

void load_npcs( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).load_npcs();
}

void load_npcs( ccb::sim::WorldRuntime &wr, map *here )
{
    require_host( wr ).load_npcs( here );
}

void unload_npcs( ccb::sim::WorldRuntime &wr )
{
    host_access::unload_npcs( require_host( wr ) );
}

void reload_npcs( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).reload_npcs();
}

void reset_npc_dispositions( ccb::sim::WorldRuntime &wr )
{
    host_access::reset_npc_dispositions( require_host( wr ) );
}

void remove_npc( ccb::sim::WorldRuntime &wr, const character_id &id )
{
    require_host( wr ).remove_npc( id );
}

void add_npc_follower( ccb::sim::WorldRuntime &wr, const character_id &id )
{
    require_host( wr ).add_npc_follower( id );
}

void remove_npc_follower( ccb::sim::WorldRuntime &wr, const character_id &id )
{
    require_host( wr ).remove_npc_follower( id );
}

std::set<character_id> get_follower_list( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).get_follower_list();
}

std::vector<npc *> allies( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).allies();
}

void validate_npc_followers( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).validate_npc_followers();
}

void validate_camps( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).validate_camps();
}

void update_unique_npc_location( ccb::sim::WorldRuntime &wr, const std::string &id,
                                 const point_abs_om loc )
{
    require_host( wr ).update_unique_npc_location( id, loc );
}

point_abs_om get_unique_npc_location( ccb::sim::WorldRuntime &wr, const std::string &id )
{
    return require_host( wr ).get_unique_npc_location( id );
}

bool unique_npc_exists( ccb::sim::WorldRuntime &wr, const std::string &id )
{
    return require_host( wr ).unique_npc_exists( id );
}

void unique_npc_despawn( ccb::sim::WorldRuntime &wr, const std::string &id )
{
    require_host( wr ).unique_npc_despawn( id );
}

point_rel_sm place_player( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest,
                           const bool quick )
{
    return require_host( wr ).place_player( dest, quick );
}

point_rel_sm place_character( ccb::sim::WorldRuntime &wr, Character &who,
                              const tripoint_bub_ms &dest, const bool quick )
{
    return require_host( wr ).place_character( who, dest, quick );
}

void place_player_overmap( ccb::sim::WorldRuntime &wr, const tripoint_abs_omt &om_dest,
                           const bool move_player )
{
    require_host( wr ).place_player_overmap( om_dest, move_player );
}

bool travel_to_dimension( ccb::sim::WorldRuntime &wr, const dimension_id dimension_destination,
                          const std::vector<npc *> &npc_travellers,
                          const std::vector<item_location> &item_travellers,
                          const std::optional<tripoint_bub_ms> item_travellers_location,
                          vehicle *veh )
{
    return require_host( wr ).travel_to_dimension( dimension_destination, npc_travellers,
            item_travellers, item_travellers_location, veh );
}

} // namespace ccb::domains::game