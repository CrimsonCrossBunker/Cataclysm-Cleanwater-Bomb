#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_WORLD_OPS_H
#define CATA_SRC_DOMAINS_GAME_WORLD_OPS_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/systems/coordinates.h"
#include "core/world_services_fwd.h"
#include "domains/game/game_types.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class cata_path;
class character_id;
class Creature;
class field_entry;
class item;
class kill_statistics;
class map;
class monster;
struct mtype;
class nc_color;
class npc;
class overmap;
class player_control;
class player_control_registry;
class npc_lifetime_registry;
class save_t;
class time_duration;
class vehicle;
enum action_id : int;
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

std::unique_ptr<ccb::sim::IWorldSimOps> create_world_sim_ops( ccb::sim::WorldRuntime &wr );
std::unique_ptr<ccb::sim::session::ISessionDomainOps> create_session_domain_ops();

unsigned int get_seed( const ccb::sim::WorldRuntime &wr );
void set_seed( ccb::sim::WorldRuntime &wr, unsigned int s );
dimension_id get_dimension_prefix( const ccb::sim::WorldRuntime &wr );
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
bool save_async_background( ccb::sim::WorldRuntime &wr );
void quicksave( ccb::sim::WorldRuntime &wr, bool automatic = false );
bool save_factions_missions_npcs( ccb::sim::WorldRuntime &wr );
bool save_maps( ccb::sim::WorldRuntime &wr );
bool save_achievements( ccb::sim::WorldRuntime &wr );
void write_memorial_file( ccb::sim::WorldRuntime &wr, std::string last_words );
void move_save_to_graveyard( ccb::sim::WorldRuntime &wr );
std::vector<std::string> list_active_saves( ccb::sim::WorldRuntime &wr );
void ensure_dimension_rollback_snapshot( ccb::sim::WorldRuntime &wr );
void discard_dimension_rollback_snapshot( ccb::sim::WorldRuntime &wr );
void save_pending_dimension_checkpoint( ccb::sim::WorldRuntime &wr );
bool save_external_options_record( ccb::sim::WorldRuntime &wr );
bool save_dimension_data( ccb::sim::WorldRuntime &wr );
bool load_dimension_data( ccb::sim::WorldRuntime &wr, bool allow_new_dimension = false );
bool load_new_character_world( ccb::sim::WorldRuntime &wr );
bool save_player_data( ccb::sim::WorldRuntime &wr );
bool load_master( ccb::sim::WorldRuntime &wr );
void autosave( ccb::sim::WorldRuntime &wr );
void init_autosave( ccb::sim::WorldRuntime &wr );
void quickload( ccb::sim::WorldRuntime &wr );
void snapshot_menu( ccb::sim::WorldRuntime &wr );
void quit_to_last_snapshot( ccb::sim::WorldRuntime &wr );
void load_static_data( ccb::sim::WorldRuntime &wr );
void load_core_data( ccb::sim::WorldRuntime &wr );
bool is_core_data_loaded( const ccb::sim::WorldRuntime &wr );
bool check_mod_data( const ccb::sim::WorldRuntime &wr, const std::vector<mod_id> &opts );
void load_world_modfiles( ccb::sim::WorldRuntime &wr );
void load_packs( ccb::sim::WorldRuntime &wr, const std::string &msg,
                 const std::vector<mod_id> &packs );
void toggle_language_to_en( ccb::sim::WorldRuntime &wr );
void reset_game_state( ccb::sim::WorldRuntime &wr );
void clear_chargen_transient_state( ccb::sim::WorldRuntime &wr );
bool reload_active_save( ccb::sim::WorldRuntime &wr, const save_t &save_file );
bool start_game( ccb::sim::WorldRuntime &wr );
void start_calendar( ccb::sim::WorldRuntime &wr );
bool has_gametype( const ccb::sim::WorldRuntime &wr );
special_game_type gametype( const ccb::sim::WorldRuntime &wr );

overmap &get_cur_om( const ccb::sim::WorldRuntime &wr );
bool overmap_only_auto_travel( const ccb::sim::WorldRuntime &wr );
bool overmap_distance_limit_line( const ccb::sim::WorldRuntime &wr, const tripoint_abs_omt &omp );
void update_overmap_seen( ccb::sim::WorldRuntime &wr, bool force = true );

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
                           bool move_player = true, bool debug_landing = false );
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
                         const tripoint_rel_ms &dp, bool stairs_move = false );
int grabbed_furn_move_time( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp );
int grabbed_furn_move_time( ccb::sim::WorldRuntime &wr, Character &who,
                            const tripoint_rel_ms &dp, bool stairs_move = false );
bool grabbed_furn_move( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp );
bool grabbed_furn_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_rel_ms &dp,
                        bool stairs_move = false );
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
void climb_down_using( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp,
                       climbing_aid_id aid, bool deploy_affordance );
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
const kill_statistics &get_kill_tracker( const ccb::sim::WorldRuntime &wr );
#if defined(__ANDROID__)
    void load_shortcuts( ccb::sim::WorldRuntime &wr, const cata_path &path );
    void save_shortcuts( ccb::sim::WorldRuntime &wr, std::ostream &fout );
#endif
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
void simulate_turn_prefix( ccb::sim::WorldRuntime &wr );
void simulate_turn_suffix( ccb::sim::WorldRuntime &wr );
void finish_character_turn( Character &u );
void update_avatar_power_display( Character &u );
void process_npc_sounds( ccb::sim::WorldRuntime &wr, Character &host );
void process_avatar_activity( Character &u, ccb::sim::WorldRuntime &wr,
                              bool poll_interrupt = true );
void update_avatar_memory( Character &u, const ccb::sim::WorldRuntime &wr );
void handle_key_blocking_activity( int timeout );
bool is_game_over( ccb::sim::WorldRuntime &wr );
void bury_screen( const ccb::sim::WorldRuntime &wr );
std::string timestamp_now();

template<typename T = Creature> T * critter_by_id( ccb::sim::WorldRuntime &wr,
        const character_id &id );
template<typename T = Creature> shared_ptr_fast<T> shared_from( ccb::sim::WorldRuntime &wr,
        const T &critter );
size_t num_creatures( const ccb::sim::WorldRuntime &wr );
bool update_zombie_pos( ccb::sim::WorldRuntime &wr, const monster &critter,
                        const tripoint_abs_ms &old_pos, const tripoint_abs_ms &new_pos );
void remove_zombie( ccb::sim::WorldRuntime &wr, const monster &critter );
void clear_zombies( ccb::sim::WorldRuntime &wr );
void shift_monsters( ccb::sim::WorldRuntime &wr, const tripoint_rel_sm &shift );
game_creature_range all_creatures( ccb::sim::WorldRuntime &wr );
game_monster_range all_monsters( ccb::sim::WorldRuntime &wr );
game_npc_range all_npcs( ccb::sim::WorldRuntime &wr );
std::vector<Creature *> get_creatures_if( ccb::sim::WorldRuntime &wr,
        const std::function<bool( const Creature & )> &pred );
std::vector<Character *> get_characters_if( ccb::sim::WorldRuntime &wr,
        const std::function<bool( const Character & )> &pred );
std::vector<npc *> get_npcs_if( ccb::sim::WorldRuntime &wr,
                                const std::function<bool( const npc & )> &pred );
Creature *get_creature_if( ccb::sim::WorldRuntime &wr,
                           const std::function<bool( const Creature & )> &pred );
Creature *is_hostile_nearby( ccb::sim::WorldRuntime &wr );
Creature *is_hostile_within( ccb::sim::WorldRuntime &wr, int distance, bool dangerous = false );
void activate_npcs( ccb::sim::WorldRuntime &wr, map &here,
                    const std::vector<shared_ptr_fast<npc>> &nearby );
npc *find_npc( ccb::sim::WorldRuntime &wr, character_id id );
npc *find_npc_by_unique_id( ccb::sim::WorldRuntime &wr, const std::string &unique_id );
void create_starting_npcs( ccb::sim::WorldRuntime &wr );
void perhaps_add_random_npc( ccb::sim::WorldRuntime &wr, bool ignore_spawn_timers_and_rates );
void validate_mounted_npcs( ccb::sim::WorldRuntime &wr );
void validate_linked_vehicles( ccb::sim::WorldRuntime &wr );
void disp_NPC_epilogues( ccb::sim::WorldRuntime &wr );
void display_faction_epilogues( ccb::sim::WorldRuntime &wr );
void display_visibility( ccb::sim::WorldRuntime &wr );
void display_lighting( ccb::sim::WorldRuntime &wr );
void display_toggle_overlay( ccb::sim::WorldRuntime &wr, action_id act );
bool display_overlay_state( const ccb::sim::WorldRuntime &wr, action_id act );
void toggle_debug_hour_timer( ccb::sim::WorldRuntime &wr );
void init_draw_async_anim_curses( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                                  const std::string &ncstr, const nc_color &nccol );
bool void_async_anim_curses( ccb::sim::WorldRuntime &wr );
void init_draw_blink_curses( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                             const std::string &ncstr, const nc_color &nccol );
void void_blink_curses( ccb::sim::WorldRuntime &wr );
bool has_blink_curses( const ccb::sim::WorldRuntime &wr );
std::optional<tripoint_rel_ms> get_veh_dir_indicator_location( const ccb::sim::WorldRuntime &wr,
        bool next );
struct vehicle_guidance_points_result {
    std::vector<tripoint_bub_ms> guides;
    std::vector<tripoint_bub_ms> estimate;
};
vehicle_guidance_points_result get_vehicle_guidance_points( const ccb::sim::WorldRuntime &wr );
float slip_down_chance( ccb::sim::WorldRuntime &wr, game_climb_maneuver maneuver,
                        climbing_aid_id aid = climbing_aid_id::NULL_ID(), bool show_chance_messages = true );
float slip_down_chance( ccb::sim::WorldRuntime &wr, const Character &who,
                        game_climb_maneuver maneuver,
                        climbing_aid_id aid = climbing_aid_id::NULL_ID(), bool show_chance_messages = true );
void vertical_notes( ccb::sim::WorldRuntime &wr, int z_before, int z_after );
bool phasing_move_enchant( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest,
                           int phase_distance = 0 );
bool phasing_move_enchant( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_bub_ms &dest,
                           int phase_distance );
bool grabbed_move( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp, bool via_ramp,
                   bool stairs_move = false );
bool grabbed_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_rel_ms &dp,
                   bool via_ramp, bool stairs_move = false, const walk_move_choices *choices = nullptr );
bool grabbed_veh_move_helper( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp,
                              bool stairs_move );
bool grabbed_veh_move_helper( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_rel_ms &dp,
                              bool stairs_move );
bool grabbed_veh_move_stairs( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp );
bool grabbed_veh_move_stairs( ccb::sim::WorldRuntime &wr, Character &who,
                              const tripoint_rel_ms &dp );
bool grabbed_veh_move( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp );
bool grabbed_veh_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_rel_ms &dp );
void control_vehicle( ccb::sim::WorldRuntime &wr,
                      const std::optional<tripoint_bub_ms> &p = std::nullopt );
void use_computer( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p );
void examine( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p, bool with_pickup = false );
void examine( ccb::sim::WorldRuntime &wr, bool with_pickup = true );
std::string get_fire_fuel_string( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp );
void pickup_all( ccb::sim::WorldRuntime &wr );
void unload_container( ccb::sim::WorldRuntime &wr,
                       const std::optional<tripoint_bub_ms> &p = std::nullopt );
void drop_in_direction( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &pnt );
void butcher( ccb::sim::WorldRuntime &wr, const std::optional<tripoint_bub_ms> &p = std::nullopt );
void reload( ccb::sim::WorldRuntime &wr, item_location &loc, bool prompt = false,
             bool empty = true );
void reload_weapon( ccb::sim::WorldRuntime &wr, bool try_everything = true );
void chat( ccb::sim::WorldRuntime &wr, const std::optional<tripoint_bub_ms> &p = std::nullopt );
bool check_near_zone( const ccb::sim::WorldRuntime &wr, const zone_type_id &type,
                      const tripoint_bub_ms &where );
bool is_zones_manager_open( const ccb::sim::WorldRuntime &wr );
void try_activate_zone_sort_viewport( ccb::sim::WorldRuntime &wr );
void display_om_pathfinding_progress( size_t open_set, size_t known_size );
std::optional<tripoint_bub_ms> look_debug( ccb::sim::WorldRuntime &wr );
std::optional<view_action> list_surroundings( ccb::sim::WorldRuntime &wr,
        bool defer_action = false );
std::optional<std::vector<tripoint_bub_ms>> safe_route_to( const ccb::sim::WorldRuntime &wr,
        Character &who, const tripoint_bub_ms &target, int threshold,
        const std::function<void( const std::string &msg )> &report,
        bool observed_destination = false );
std::optional<tripoint_bub_ms> point_selection_menu( ccb::sim::WorldRuntime &wr,
        const std::vector<tripoint_bub_ms> &pts, bool up = true );
bool try_get_right_click_action( ccb::sim::WorldRuntime &wr, action_id &act,
                                 tripoint_bub_ms &mouse_target );
bool try_get_left_click_action( ccb::sim::WorldRuntime &wr, action_id &act,
                                const tripoint_bub_ms &mouse_target );
bool queue_contextual_actions( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &target,
                               const std::vector<action_id> &actions );
vehicle *place_vehicle_nearby( ccb::sim::WorldRuntime &wr, const vproto_id &id,
                               const point_abs_omt &origin, int min_distance, int max_distance,
                               const std::vector<std::string> &omt_search_types = {} );

int apply_desired_move_mode_before_action( ccb::sim::WorldRuntime &wr, bool is_move_mode_action );
void start_open_tile_activity( Character &who );
void start_close_tile_activity( Character &who, const tripoint_bub_ms &pos );
void start_bash_tile_activity( Character &who, const tripoint_bub_ms &pos );
void start_workout_activity( Character &who );
void toggle_auto_travel_mode( ccb::sim::WorldRuntime &wr );
void toggle_safe_mode_action( ccb::sim::WorldRuntime &wr );
void ignore_enemy_or_laser_safe_mode( ccb::sim::WorldRuntime &wr );
bool try_whitelist_last_seen_enemy( ccb::sim::WorldRuntime &wr );
void commit_avatar_suicide( ccb::sim::WorldRuntime &wr );
void finalize_avatar_quit( ccb::sim::WorldRuntime &wr, quit_status status,
                           bool use_local_memory );
void consume_avatar_moves_for_mp_dispatch( Character &who );
void post_avatar_walk_effects( ccb::sim::WorldRuntime &wr, int pre_walk_moves,
                               int desired_move_mode_cost, const item_location &weapon );
bool finalize_avatar_action_turn( ccb::sim::WorldRuntime &wr, action_id act,
                                  int before_action_moves, int elapsed_timeout_moves );

} // namespace ccb::domains::game

namespace turn_handler
{
bool cleanup_at_end_for_runtime( ccb::sim::WorldRuntime &wr );
} // namespace turn_handler

units::temperature_delta get_heat_radiation( const ccb::sim::WorldRuntime &wr,
        const tripoint_bub_ms &location );
int get_best_fire( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &location );

struct nearby_fire_heat {
    int best_fire = 0;
    bool adjacent_flame = false;
    units::temperature_delta radiation = 0_C_delta;
    units::temperature_delta flame_radiation = 0_C_delta;
};

nearby_fire_heat get_nearby_fire_heat( const ccb::sim::WorldRuntime &wr,
                                       const tripoint_bub_ms &location );
units::temperature_delta get_convection_temperature( const ccb::sim::WorldRuntime &wr,
        const tripoint_bub_ms &location );

#endif // CATA_SRC_DOMAINS_GAME_WORLD_OPS_H