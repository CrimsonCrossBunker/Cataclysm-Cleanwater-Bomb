#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_WORLD_OPS_H
#define CATA_SRC_DOMAINS_GAME_WORLD_OPS_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "coordinates.h"
#include "core/world_services_fwd.h"
#include "domains/game/game_types.h"
#include "enums.h"
#include "item_location.h"
#include "memory_fast.h"
#include "point.h"
#include "type_id.h"
#include "units_fwd.h"

class Character;
class character_id;
class Creature;
class field_entry;
class game;
class item;
class map;
class monster;
class mtype;
class npc;
class overmap;
class save_t;
class time_duration;
class vehicle;
struct view_action;

namespace ccb::sim
{
class IWorldSimOps;
class WorldRuntime;
namespace session
{
class ISessionDomainOps;
} // namespace session
} // namespace ccb::sim

namespace ccb::domains::game
{

std::unique_ptr<ccb::sim::IWorldSimOps> create_world_sim_ops( ::game &gm );
std::unique_ptr<ccb::sim::session::ISessionDomainOps> create_session_domain_ops();

::game *legacy_host( ccb::sim::WorldRuntime &wr ) noexcept;
const ::game *legacy_host( const ccb::sim::WorldRuntime &wr ) noexcept;

unsigned int get_seed( const ccb::sim::WorldRuntime &wr );
void set_seed( ccb::sim::WorldRuntime &wr, unsigned int s );
dimension_id get_dimension_prefix( ccb::sim::WorldRuntime &wr );
void set_npcs_dirty( ccb::sim::WorldRuntime &wr );
void set_critter_died( ccb::sim::WorldRuntime &wr );

character_id assign_npc_id( ccb::sim::WorldRuntime &wr );
void observe_npc_id( ccb::sim::WorldRuntime &wr, character_id id );
int assign_mission_id( ccb::sim::WorldRuntime &wr );
std::int64_t assign_item_uid( ccb::sim::WorldRuntime &wr );
std::int64_t assign_monster_uid( ccb::sim::WorldRuntime &wr );
void observe_monster_uid( ccb::sim::WorldRuntime &wr, std::int64_t uid );
std::int64_t assign_vehicle_uid( ccb::sim::WorldRuntime &wr );
void observe_vehicle_uid( ccb::sim::WorldRuntime &wr, std::int64_t uid );
std::int64_t assign_construction_uid( ccb::sim::WorldRuntime &wr );
void observe_construction_uid( ccb::sim::WorldRuntime &wr, std::int64_t uid );

void bind_local_player_control( ccb::sim::WorldRuntime &wr );
bool setup( ccb::sim::WorldRuntime &wr );
bool load( ccb::sim::WorldRuntime &wr, const std::string &world );
bool load( ccb::sim::WorldRuntime &wr, const save_t &name );
void load_map( ccb::sim::WorldRuntime &wr, const tripoint_abs_sm &pos_sm,
               bool pump_events = false );
bool save( ccb::sim::WorldRuntime &wr );
void quicksave( ccb::sim::WorldRuntime &wr, bool automatic = false );
bool save_factions_missions_npcs( ccb::sim::WorldRuntime &wr );
bool save_maps( ccb::sim::WorldRuntime &wr );
bool save_achievements( ccb::sim::WorldRuntime &wr );
void write_memorial_file( ccb::sim::WorldRuntime &wr, std::string last_words );
void move_save_to_graveyard( ccb::sim::WorldRuntime &wr );
std::vector<std::string> list_active_saves( ccb::sim::WorldRuntime &wr );
void ensure_dimension_rollback_snapshot( ccb::sim::WorldRuntime &wr );

overmap &get_cur_om( const ccb::sim::WorldRuntime &wr );
bool overmap_only_auto_travel( const ccb::sim::WorldRuntime &wr );
bool overmap_distance_limit_line( const ccb::sim::WorldRuntime &wr, const tripoint_abs_omt &omp );
void update_overmap_seen( ccb::sim::WorldRuntime &wr );

point_rel_sm update_map( ccb::sim::WorldRuntime &wr, Character &p, bool z_level_changed = false );
point_rel_sm update_map( ccb::sim::WorldRuntime &wr, int &x, int &y,
                         bool z_level_changed = false );
bool is_empty( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p );
bool is_empty( ccb::sim::WorldRuntime &wr, map *here, const tripoint_abs_ms &p );
bool is_sheltered( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p );
bool is_sheltered( ccb::sim::WorldRuntime &wr, map *here, const tripoint_bub_ms &p );
bool is_in_sunlight( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p );
bool is_in_sunlight( ccb::sim::WorldRuntime &wr, map *here, const tripoint_bub_ms &p );
float natural_light_level( const ccb::sim::WorldRuntime &wr, int zlev );
unsigned char light_level( const ccb::sim::WorldRuntime &wr, int zlev );
void reset_light_level( ccb::sim::WorldRuntime &wr );
bool check_zone( const ccb::sim::WorldRuntime &wr, const zone_type_id &type,
                 const tripoint_bub_ms &where );

void cleanup_dead( ccb::sim::WorldRuntime &wr );
bool swap_critters( ccb::sim::WorldRuntime &wr, Creature &a, Creature &b );
bool fling_creature( ccb::sim::WorldRuntime &wr, Creature *c, const units::angle &dir,
                     float flvel, bool controlled = false, bool intentional = false );
void knockback( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &s,
                const tripoint_bub_ms &t, int force, int stun, int dam_mult );
void knockback( ccb::sim::WorldRuntime &wr, std::vector<tripoint_bub_ms> &traj,
                int stun, int dam_mult );
void mon_info_update( ccb::sim::WorldRuntime &wr );
void despawn_monster( ccb::sim::WorldRuntime &wr, monster &critter );
void despawn_nonlocal_monsters( ccb::sim::WorldRuntime &wr );
void unload_creatures_outside_resident_maps( ccb::sim::WorldRuntime &wr );

monster *place_critter_at( ccb::sim::WorldRuntime &wr, const mtype_id &id,
                           const tripoint_bub_ms &p );
monster *place_critter_at( ccb::sim::WorldRuntime &wr, const shared_ptr_fast<monster> &mon,
                           const tripoint_bub_ms &p );
monster *place_critter_around( ccb::sim::WorldRuntime &wr, const mtype_id &id,
                               const tripoint_bub_ms &center, int radius );
monster *place_critter_around( ccb::sim::WorldRuntime &wr, const shared_ptr_fast<monster> &mon,
                               const tripoint_bub_ms &center, int radius, bool forced = false );
monster *place_critter_within( ccb::sim::WorldRuntime &wr, const mtype_id &id,
                               const tripoint_range<tripoint_bub_ms> &range );
monster *place_critter_within( ccb::sim::WorldRuntime &wr, const shared_ptr_fast<monster> &mon,
                               const tripoint_range<tripoint_bub_ms> &range );
monster *place_critter_at_or_within( ccb::sim::WorldRuntime &wr,
                                     const shared_ptr_fast<monster> &mon, map *here,
                                     const tripoint_bub_ms &center,
                                     const tripoint_range<tripoint_bub_ms> &range );
bool spawn_hallucination( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p );
bool spawn_hallucination( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                          const mtype_id &mt, std::optional<time_duration> lifespan );
bool spawn_npc( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                const string_id<npc_template> &npc_class, std::string &unique_id,
                std::vector<trait_id> &traits, std::optional<time_duration> lifespan );
bool find_nearby_spawn_point( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &target,
                              const mtype_id &mt, int min_radius, int max_radius,
                              tripoint_bub_ms &point, bool outdoor_only, bool indoor_only,
                              bool open_air_allowed = false );
bool find_nearby_spawn_point( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &target,
                              int min_radius, int max_radius, tripoint_bub_ms &point,
                              bool outdoor_only, bool indoor_only, bool open_air_allowed = false );

void load_npcs( ccb::sim::WorldRuntime &wr );
void load_npcs( ccb::sim::WorldRuntime &wr, map *here );
void unload_npcs( ccb::sim::WorldRuntime &wr );
void reload_npcs( ccb::sim::WorldRuntime &wr );
void reset_npc_dispositions( ccb::sim::WorldRuntime &wr );
void remove_npc( ccb::sim::WorldRuntime &wr, const character_id &id );
void add_npc_follower( ccb::sim::WorldRuntime &wr, const character_id &id );
void remove_npc_follower( ccb::sim::WorldRuntime &wr, const character_id &id );
std::set<character_id> get_follower_list( ccb::sim::WorldRuntime &wr );
std::vector<npc *> allies( ccb::sim::WorldRuntime &wr );
void validate_npc_followers( ccb::sim::WorldRuntime &wr );
void validate_camps( ccb::sim::WorldRuntime &wr );
void update_unique_npc_location( ccb::sim::WorldRuntime &wr, const std::string &id,
                                 point_abs_om loc );
point_abs_om get_unique_npc_location( ccb::sim::WorldRuntime &wr, const std::string &id );
bool unique_npc_exists( ccb::sim::WorldRuntime &wr, const std::string &id );
void unique_npc_despawn( ccb::sim::WorldRuntime &wr, const std::string &id );

point_rel_sm place_player( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest,
                           bool quick = false );
point_rel_sm place_character( ccb::sim::WorldRuntime &wr, Character &who,
                              const tripoint_bub_ms &dest, bool quick = false );
void place_player_overmap( ccb::sim::WorldRuntime &wr, const tripoint_abs_omt &om_dest,
                           bool move_player = true );
bool travel_to_dimension( ccb::sim::WorldRuntime &wr, dimension_id dimension_destination,
                          const std::vector<npc *> &npc_travellers,
                          const std::vector<item_location> &item_travellers,
                          std::optional<tripoint_bub_ms> item_travellers_location,
                          vehicle *veh = nullptr );

void vertical_move( ccb::sim::WorldRuntime &wr, int z, bool force, bool peeking = false );
void vertical_move( ccb::sim::WorldRuntime &wr, Character &who, int z, bool force,
                    bool peeking = false, const vertical_move_choices *choices = nullptr );
bool slip_down( ccb::sim::WorldRuntime &wr, game_climb_maneuver maneuver,
                climbing_aid_id aid = climbing_aid_id::NULL_ID(), bool show_chance_messages = true );
bool slip_down( ccb::sim::WorldRuntime &wr, Character &who, game_climb_maneuver maneuver,
                climbing_aid_id aid = climbing_aid_id::NULL_ID(), bool show_chance_messages = true );
std::optional<tripoint_bub_ms> find_stairs( ccb::sim::WorldRuntime &wr, const map &mp,
        int z_after, const tripoint_bub_ms &pos );
std::optional<tripoint_bub_ms> find_or_make_stairs( ccb::sim::WorldRuntime &wr, map &mp,
        int z_after, bool &rope_ladder, bool peeking, const tripoint_bub_ms &pos );
std::optional<tripoint_bub_ms> find_or_make_stairs( ccb::sim::WorldRuntime &wr, Character &who,
        map &mp, int z_after, bool &rope_ladder, bool peeking, const tripoint_bub_ms &pos,
        const vertical_move_choices *choices );
bool vertical_shift( ccb::sim::WorldRuntime &wr, int z_after );
void moving_vehicle_dismount( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc );
void moving_vehicle_dismount( ccb::sim::WorldRuntime &wr, Character &who,
                              const tripoint_bub_ms &dest_loc );
bool phasing_move( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest,
                   bool via_ramp = false );
bool phasing_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_bub_ms &dest,
                   bool via_ramp = false );
bool can_move_furniture( ccb::sim::WorldRuntime &wr, tripoint_bub_ms fdest,
                         const tripoint_rel_ms &dp );
bool can_move_furniture( ccb::sim::WorldRuntime &wr, Character &who, tripoint_bub_ms fdest,
                         const tripoint_rel_ms &dp );
int grabbed_furn_move_time( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp );
int grabbed_furn_move_time( ccb::sim::WorldRuntime &wr, Character &who,
                            const tripoint_rel_ms &dp );
bool grabbed_furn_move( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp );
bool grabbed_furn_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_rel_ms &dp );
bool walk_move( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest, bool via_ramp = false,
                bool furniture_move = false );
bool walk_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_bub_ms &dest,
                bool via_ramp = false, bool furniture_move = false,
                const walk_move_choices *choices = nullptr );
void start_hauling( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &pos );
void start_hauling( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_bub_ms &pos );
void on_move_effects( ccb::sim::WorldRuntime &wr );
void on_move_effects( ccb::sim::WorldRuntime &wr, Character &who );

void climb_down( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp );
bool climb_down_menu_pick( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp, int retval );
bool can_climb_down_using( ccb::sim::WorldRuntime &wr, Character &who,
                           const tripoint_bub_ms &examp, climbing_aid_id aid );
std::optional<std::string> climb_down_prompt( ccb::sim::WorldRuntime &wr, Character &you,
        const tripoint_bub_ms &examp, climbing_aid_id aid );
void climb_down_using( ccb::sim::WorldRuntime &wr, Character &you,
                       const tripoint_bub_ms &examp, climbing_aid_id aid,
                       bool deploy_affordance, bool confirmed );

bool check_safe_mode_allowed( ccb::sim::WorldRuntime &wr, bool repeat_safe_mode_warnings = true );
void set_safe_mode( ccb::sim::WorldRuntime &wr, safe_mode_type mode );
bool cancel_activity_query( ccb::sim::WorldRuntime &wr, const std::string &text );
bool cancel_activity_or_ignore_query( ccb::sim::WorldRuntime &wr, distraction_type type,
                                      const std::string &text );
bool portal_storm_query( ccb::sim::WorldRuntime &wr, distraction_type type,
                         const std::string &text );

void open_gate( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p );
bool disable_robot( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p );
bool revive_corpse( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p, item &it );
bool revive_corpse( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p, item &it, int radius );
void assign_revive_form( ccb::sim::WorldRuntime &wr, item &it, tripoint_bub_ms p );
void save_cyborg( ccb::sim::WorldRuntime &wr, item *cyborg, const tripoint_bub_ms &couch_pos,
                  Character &installer );
void water_affect_items( const ccb::sim::WorldRuntime &wr, Character &ch );
void on_witness_theft( ccb::sim::WorldRuntime &wr, const item &target );
void on_witness_theft( ccb::sim::WorldRuntime &wr, const item &target, Character &p );
std::string local_faction_action_warning( const ccb::sim::WorldRuntime &wr, Character &who,
        bool public_goods = false );
bool warn_player_maybe_anger_local_faction( const ccb::sim::WorldRuntime &wr,
        bool really_bad_offense = false, bool asking_for_public_goods = false );
bool warn_character_maybe_anger_local_faction( const ccb::sim::WorldRuntime &wr, Character &who,
        bool really_bad_offense, bool public_goods, std::optional<bool> consent );

void catch_a_monster( ccb::sim::WorldRuntime &wr, monster *fish, const tripoint_bub_ms &pos,
                      Character *p, const time_duration &catch_duration );
std::unordered_set<tripoint_abs_ms> get_fishable_locations_abs( ccb::sim::WorldRuntime &wr,
        int distance, const tripoint_bub_ms &fish_pos );
std::unordered_set<tripoint_bub_ms> get_fishable_locations_bub( ccb::sim::WorldRuntime &wr,
        int distance, const tripoint_bub_ms &fish_pos );
std::vector<monster *> get_fishable_monsters( ccb::sim::WorldRuntime &wr,
        std::unordered_set<tripoint_abs_ms> &fishable_locations );
std::vector<monster *> get_fishable_monsters( ccb::sim::WorldRuntime &wr,
        std::unordered_set<tripoint_bub_ms> &fishable_locations );

pulp_data calculate_character_ability_to_pulp( ccb::sim::WorldRuntime &wr, const Character &you );
pulp_data calculate_pulpability( ccb::sim::WorldRuntime &wr, const Character &you,
                                 const mtype &corpse_mtype );
pulp_data calculate_pulpability( ccb::sim::WorldRuntime &wr, const Character &you,
                                 const mtype &corpse_mtype, pulp_data pd );
bool can_pulp_corpse( ccb::sim::WorldRuntime &wr, const Character &you,
                      const mtype &corpse_mtype );
bool can_pulp_corpse( ccb::sim::WorldRuntime &wr, const pulp_data &pd );
bool can_pulp_acid_corpse( ccb::sim::WorldRuntime &wr, const Character &you,
                           const mtype &corpse_mtype );

std::vector<vehicle *> get_vehicles_if( ccb::sim::WorldRuntime &wr,
                                        const std::function<bool( const vehicle & )> &pred );
vehicle *remoteveh( ccb::sim::WorldRuntime &wr );
void setremoteveh( ccb::sim::WorldRuntime &wr, vehicle *veh );
bool is_dangerous_tile( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc );
std::vector<std::string> get_dangerous_tile( const ccb::sim::WorldRuntime &wr,
        const tripoint_bub_ms &dest_loc, size_t max = 0 );
std::vector<std::string> get_dangerous_tile( const ccb::sim::WorldRuntime &wr,
        const Character &who, const tripoint_bub_ms &dest_loc, size_t max = 0 );
bool prompt_dangerous_tile( const ccb::sim::WorldRuntime &wr, Character &who,
                            const tripoint_bub_ms &dest_loc,
                            std::vector<std::string> *harmful_stuff = nullptr );
bool prompt_dangerous_tile( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc,
                            std::vector<std::string> *harmful_stuff = nullptr );
Creature *is_hostile_very_close( ccb::sim::WorldRuntime &wr, bool dangerous = false );
field_entry *is_in_dangerous_field( ccb::sim::WorldRuntime &wr );

void pickup( ccb::sim::WorldRuntime &wr );
void pickup( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p );
void reload_wielded( ccb::sim::WorldRuntime &wr, bool prompt = false );
void insert_item( ccb::sim::WorldRuntime &wr );
void insert_item( ccb::sim::WorldRuntime &wr, drop_locations &targets );
void exam_vehicle( ccb::sim::WorldRuntime &wr, vehicle &veh,
                   const point_rel_ms &cp = point_rel_ms::zero, int deck = -1 );
void exam_appliance( ccb::sim::WorldRuntime &wr, vehicle &veh,
                     const point_rel_ms &cp = point_rel_ms::zero );
void peek( ccb::sim::WorldRuntime &wr );
void peek( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p );
look_around_result look_from( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                              bool standing = false, int z_range = -1 );
bool apply_view_action( ccb::sim::WorldRuntime &wr, const view_action &selection );
bool npc_menu( ccb::sim::WorldRuntime &wr, npc &who );
void death_screen( ccb::sim::WorldRuntime &wr );
void execute_contextual_action( ccb::sim::WorldRuntime &wr, action_id action,
                                const tripoint_bub_ms &target );
void wait_popup_reset( ccb::sim::WorldRuntime &wr );
void set_driving_view_offset( ccb::sim::WorldRuntime &wr, const point_rel_ms &p );
void calc_driving_offset( ccb::sim::WorldRuntime &wr, vehicle *veh = nullptr );
void shift_destination_preview( ccb::sim::WorldRuntime &wr, const point_rel_ms &delta );
void vehicle_turning_assist( ccb::sim::WorldRuntime &wr );
bool is_vehicle_guidance( const ccb::sim::WorldRuntime &wr );
void toggle_vehicle_guidance( ccb::sim::WorldRuntime &wr );
void set_first_redraw_since_waiting_started( ccb::sim::WorldRuntime &wr, bool val );
bool step_headless_turn( ccb::sim::WorldRuntime &wr, bool process_avatar_activities = true );

} // namespace ccb::domains::game

units::temperature_delta get_heat_radiation( const ccb::sim::WorldRuntime &wr,
        const tripoint_bub_ms &location );
int get_best_fire( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &location );
units::temperature_delta get_convection_temperature( const ccb::sim::WorldRuntime &wr,
        const tripoint_bub_ms &location );

#endif // CATA_SRC_DOMAINS_GAME_WORLD_OPS_H