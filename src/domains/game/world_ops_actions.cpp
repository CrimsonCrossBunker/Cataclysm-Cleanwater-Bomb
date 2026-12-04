#include "domains/game/world_ops.h"
#include "domains/game/world_ops_internal.h"

#include "game.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::game
{

using detail::require_const_host;
using detail::require_host;

void vertical_move( ccb::sim::WorldRuntime &wr, const int z, const bool force, const bool peeking )
{
    require_host( wr ).vertical_move( wr.player(), z, force, peeking );
}

void vertical_move( ccb::sim::WorldRuntime &wr, Character &who, const int z, const bool force,
                    const bool peeking, const vertical_move_choices *choices )
{
    require_host( wr ).vertical_move( who, z, force, peeking, choices );
}

bool slip_down( ccb::sim::WorldRuntime &wr, const game_climb_maneuver maneuver,
                const climbing_aid_id aid, const bool show_chance_messages )
{
    return require_host( wr ).slip_down( maneuver, aid, show_chance_messages );
}

bool slip_down( ccb::sim::WorldRuntime &wr, Character &who, const game_climb_maneuver maneuver,
                const climbing_aid_id aid, const bool show_chance_messages )
{
    return require_host( wr ).slip_down( who, maneuver, aid, show_chance_messages );
}

std::optional<tripoint_bub_ms> find_stairs( ccb::sim::WorldRuntime &wr, const map &mp,
        const int z_after, const tripoint_bub_ms &pos )
{
    return require_host( wr ).find_stairs( mp, z_after, pos );
}

std::optional<tripoint_bub_ms> find_or_make_stairs( ccb::sim::WorldRuntime &wr, map &mp,
        const int z_after, bool &rope_ladder, const bool peeking, const tripoint_bub_ms &pos )
{
    return require_host( wr ).find_or_make_stairs( mp, z_after, rope_ladder, peeking, pos );
}

std::optional<tripoint_bub_ms> find_or_make_stairs( ccb::sim::WorldRuntime &wr, Character &who,
        map &mp, const int z_after, bool &rope_ladder, const bool peeking,
        const tripoint_bub_ms &pos, const vertical_move_choices *choices )
{
    return require_host( wr ).find_or_make_stairs( who, mp, z_after, rope_ladder, peeking, pos,
            choices );
}

bool vertical_shift( ccb::sim::WorldRuntime &wr, const int z_after )
{
    return require_host( wr ).vertical_shift( z_after );
}

void moving_vehicle_dismount( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc )
{
    require_host( wr ).moving_vehicle_dismount( dest_loc );
}

void moving_vehicle_dismount( ccb::sim::WorldRuntime &wr, Character &who,
                              const tripoint_bub_ms &dest_loc )
{
    require_host( wr ).moving_vehicle_dismount( who, dest_loc );
}

bool phasing_move( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest, const bool via_ramp )
{
    return require_host( wr ).phasing_move( dest, via_ramp );
}

bool phasing_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_bub_ms &dest,
                   const bool via_ramp )
{
    return require_host( wr ).phasing_move( who, dest, via_ramp );
}

bool can_move_furniture( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms fdest,
                         const tripoint_rel_ms &dp )
{
    return require_host( wr ).can_move_furniture( fdest, dp );
}

bool can_move_furniture( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_bub_ms fdest,
                         const tripoint_rel_ms &dp )
{
    return require_host( wr ).can_move_furniture( who, fdest, dp );
}

int grabbed_furn_move_time( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp )
{
    return require_host( wr ).grabbed_furn_move_time( dp );
}

int grabbed_furn_move_time( ccb::sim::WorldRuntime &wr, Character &who,
                            const tripoint_rel_ms &dp )
{
    return require_host( wr ).grabbed_furn_move_time( who, dp );
}

bool grabbed_furn_move( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp )
{
    return require_host( wr ).grabbed_furn_move( dp );
}

bool grabbed_furn_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_rel_ms &dp )
{
    return require_host( wr ).grabbed_furn_move( who, dp );
}

bool walk_move( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest, const bool via_ramp,
                const bool furniture_move )
{
    return require_host( wr ).walk_move( dest, via_ramp, furniture_move );
}

bool walk_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_bub_ms &dest,
                const bool via_ramp, const bool furniture_move, const walk_move_choices *choices )
{
    return require_host( wr ).walk_move( who, dest, via_ramp, furniture_move, choices );
}

void start_hauling( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &pos )
{
    require_host( wr ).start_hauling( pos );
}

void start_hauling( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_bub_ms &pos )
{
    require_host( wr ).start_hauling( who, pos );
}

void on_move_effects( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).on_move_effects();
}

void on_move_effects( ccb::sim::WorldRuntime &wr, Character &who )
{
    require_host( wr ).on_move_effects( who );
}

void climb_down( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp )
{
    require_host( wr ).climb_down( examp );
}

bool climb_down_menu_pick( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp,
                           const int retval )
{
    return require_host( wr ).climb_down_menu_pick( examp, retval );
}

bool can_climb_down_using( ccb::sim::WorldRuntime &wr, Character &who,
                           const tripoint_bub_ms &examp, const climbing_aid_id aid )
{
    return require_host( wr ).can_climb_down_using( who, examp, aid );
}

std::optional<std::string> climb_down_prompt( ccb::sim::WorldRuntime &wr, Character &you,
        const tripoint_bub_ms &examp, const climbing_aid_id aid )
{
    return require_host( wr ).climb_down_prompt( you, examp, aid );
}

void climb_down_using( ccb::sim::WorldRuntime &wr, Character &you,
                       const tripoint_bub_ms &examp, const climbing_aid_id aid,
                       const bool deploy_affordance, const bool confirmed )
{
    require_host( wr ).climb_down_using( you, examp, aid, deploy_affordance, confirmed );
}

bool check_safe_mode_allowed( ccb::sim::WorldRuntime &wr, const bool repeat_safe_mode_warnings )
{
    return require_host( wr ).check_safe_mode_allowed( repeat_safe_mode_warnings );
}

void set_safe_mode( ccb::sim::WorldRuntime &wr, const safe_mode_type mode )
{
    require_host( wr ).set_safe_mode( mode );
}

bool cancel_activity_query( ccb::sim::WorldRuntime &wr, const std::string &text )
{
    return require_host( wr ).cancel_activity_query( text );
}

bool cancel_activity_or_ignore_query( ccb::sim::WorldRuntime &wr, const distraction_type type,
                                      const std::string &text )
{
    return require_host( wr ).cancel_activity_or_ignore_query( type, text );
}

bool portal_storm_query( ccb::sim::WorldRuntime &wr, const distraction_type type,
                         const std::string &text )
{
    return require_host( wr ).portal_storm_query( type, text );
}

void open_gate( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    require_host( wr ).open_gate( p );
}

bool disable_robot( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    return require_host( wr ).disable_robot( p );
}

bool revive_corpse( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p, item &it )
{
    return require_host( wr ).revive_corpse( p, it );
}

bool revive_corpse( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p, item &it,
                    const int radius )
{
    return require_host( wr ).revive_corpse( p, it, radius );
}

void assign_revive_form( ccb::sim::WorldRuntime &wr, item &it, const tripoint_bub_ms p )
{
    require_host( wr ).assign_revive_form( it, p );
}

void save_cyborg( ccb::sim::WorldRuntime &wr, item *cyborg, const tripoint_bub_ms &couch_pos,
                  Character &installer )
{
    require_host( wr ).save_cyborg( cyborg, couch_pos, installer );
}

void water_affect_items( const ccb::sim::WorldRuntime &wr, Character &ch )
{
    require_const_host( wr ).water_affect_items( ch );
}

void on_witness_theft( ccb::sim::WorldRuntime &wr, const item &target )
{
    require_host( wr ).on_witness_theft( target );
}

void on_witness_theft( ccb::sim::WorldRuntime &wr, const item &target, Character &p )
{
    require_host( wr ).on_witness_theft( target, p );
}

std::string local_faction_action_warning( const ccb::sim::WorldRuntime &wr, Character &who,
        const bool public_goods )
{
    return require_const_host( wr ).local_faction_action_warning( who, public_goods );
}

bool warn_player_maybe_anger_local_faction( const ccb::sim::WorldRuntime &wr,
        const bool really_bad_offense, const bool asking_for_public_goods )
{
    return require_const_host( wr ).warn_player_maybe_anger_local_faction(
               really_bad_offense, asking_for_public_goods );
}

bool warn_character_maybe_anger_local_faction( const ccb::sim::WorldRuntime &wr, Character &who,
        const bool really_bad_offense, const bool public_goods, const std::optional<bool> consent )
{
    return require_const_host( wr ).warn_character_maybe_anger_local_faction(
               who, really_bad_offense, public_goods, consent );
}

void catch_a_monster( ccb::sim::WorldRuntime &wr, monster *fish, const tripoint_bub_ms &pos,
                      Character *p, const time_duration &catch_duration )
{
    require_host( wr ).catch_a_monster( fish, pos, p, catch_duration );
}

std::unordered_set<tripoint_abs_ms> get_fishable_locations_abs( ccb::sim::WorldRuntime &wr,
        const int distance, const tripoint_bub_ms &fish_pos )
{
    return require_host( wr ).get_fishable_locations_abs( distance, fish_pos );
}

std::unordered_set<tripoint_bub_ms> get_fishable_locations_bub( ccb::sim::WorldRuntime &wr,
        const int distance, const tripoint_bub_ms &fish_pos )
{
    return require_host( wr ).get_fishable_locations_bub( distance, fish_pos );
}

std::vector<monster *> get_fishable_monsters( ccb::sim::WorldRuntime &wr,
        std::unordered_set<tripoint_abs_ms> &fishable_locations )
{
    return require_host( wr ).get_fishable_monsters( fishable_locations );
}

std::vector<monster *> get_fishable_monsters( ccb::sim::WorldRuntime &wr,
        std::unordered_set<tripoint_bub_ms> &fishable_locations )
{
    return require_host( wr ).get_fishable_monsters( fishable_locations );
}

pulp_data calculate_character_ability_to_pulp( ccb::sim::WorldRuntime &wr, const Character &you )
{
    return require_host( wr ).calculate_character_ability_to_pulp( you );
}

pulp_data calculate_pulpability( ccb::sim::WorldRuntime &wr, const Character &you,
                                 const mtype &corpse_mtype )
{
    return require_host( wr ).calculate_pulpability( you, corpse_mtype );
}

pulp_data calculate_pulpability( ccb::sim::WorldRuntime &wr, const Character &you,
                                 const mtype &corpse_mtype, pulp_data pd )
{
    return require_host( wr ).calculate_pulpability( you, corpse_mtype, pd );
}

bool can_pulp_corpse( ccb::sim::WorldRuntime &wr, const Character &you,
                      const mtype &corpse_mtype )
{
    return require_host( wr ).can_pulp_corpse( you, corpse_mtype );
}

bool can_pulp_corpse( ccb::sim::WorldRuntime &wr, const pulp_data &pd )
{
    return require_host( wr ).can_pulp_corpse( pd );
}

bool can_pulp_acid_corpse( ccb::sim::WorldRuntime &wr, const Character &you,
                           const mtype &corpse_mtype )
{
    return require_host( wr ).can_pulp_acid_corpse( you, corpse_mtype );
}

std::vector<vehicle *> get_vehicles_if( ccb::sim::WorldRuntime &wr,
                                        const std::function<bool( const vehicle & )> &pred )
{
    return require_host( wr ).get_vehicles_if( pred );
}

vehicle *remoteveh( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).remoteveh();
}

void setremoteveh( ccb::sim::WorldRuntime &wr, vehicle *veh )
{
    require_host( wr ).setremoteveh( veh );
}

bool is_dangerous_tile( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc )
{
    return require_const_host( wr ).is_dangerous_tile( dest_loc );
}

std::vector<std::string> get_dangerous_tile( const ccb::sim::WorldRuntime &wr,
        const tripoint_bub_ms &dest_loc, const size_t max )
{
    return require_const_host( wr ).get_dangerous_tile( dest_loc, max );
}

std::vector<std::string> get_dangerous_tile( const ccb::sim::WorldRuntime &wr,
        const Character &who, const tripoint_bub_ms &dest_loc, const size_t max )
{
    return require_const_host( wr ).get_dangerous_tile( who, dest_loc, max );
}

bool prompt_dangerous_tile( const ccb::sim::WorldRuntime &wr, Character &who,
                            const tripoint_bub_ms &dest_loc,
                            std::vector<std::string> *harmful_stuff )
{
    return require_const_host( wr ).prompt_dangerous_tile( who, dest_loc, harmful_stuff );
}

bool prompt_dangerous_tile( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc,
                            std::vector<std::string> *harmful_stuff )
{
    return require_const_host( wr ).prompt_dangerous_tile( dest_loc, harmful_stuff );
}

Creature *is_hostile_very_close( ccb::sim::WorldRuntime &wr, const bool dangerous )
{
    return require_host( wr ).is_hostile_very_close( dangerous );
}

field_entry *is_in_dangerous_field( ccb::sim::WorldRuntime &wr )
{
    return require_host( wr ).is_in_dangerous_field();
}

void pickup( ccb::sim::WorldRuntime &wr )
{
    host_access::pickup( require_host( wr ) );
}

void pickup( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    require_host( wr ).pickup( p );
}

void reload_wielded( ccb::sim::WorldRuntime &wr, const bool prompt )
{
    require_host( wr ).reload_wielded( prompt );
}

void insert_item( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).insert_item();
}

void insert_item( ccb::sim::WorldRuntime &wr, drop_locations &targets )
{
    require_host( wr ).insert_item( targets );
}

void exam_vehicle( ccb::sim::WorldRuntime &wr, vehicle &veh, const point_rel_ms &cp,
                   const int deck )
{
    require_host( wr ).exam_vehicle( veh, cp, deck );
}

void exam_appliance( ccb::sim::WorldRuntime &wr, vehicle &veh, const point_rel_ms &cp )
{
    require_host( wr ).exam_appliance( veh, cp );
}

void peek( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).peek();
}

void peek( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    require_host( wr ).peek( p );
}

look_around_result look_from( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                              const bool standing, const int z_range )
{
    return require_host( wr ).look_from( p, standing, z_range );
}

bool apply_view_action( ccb::sim::WorldRuntime &wr, const view_action &selection )
{
    return require_host( wr ).apply_view_action( selection );
}

bool npc_menu( ccb::sim::WorldRuntime &wr, npc &who )
{
    return require_host( wr ).npc_menu( who );
}

void death_screen( ccb::sim::WorldRuntime &wr )
{
    host_access::death_screen( require_host( wr ) );
}

void execute_contextual_action( ccb::sim::WorldRuntime &wr, const action_id action,
                                const tripoint_bub_ms &target )
{
    require_host( wr ).execute_contextual_action( action, target );
}

void wait_popup_reset( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).wait_popup_reset();
}

void set_driving_view_offset( ccb::sim::WorldRuntime &wr, const point_rel_ms &p )
{
    require_host( wr ).set_driving_view_offset( p );
}

void calc_driving_offset( ccb::sim::WorldRuntime &wr, vehicle *veh )
{
    require_host( wr ).calc_driving_offset( veh );
}

void shift_destination_preview( ccb::sim::WorldRuntime &wr, const point_rel_ms &delta )
{
    require_host( wr ).shift_destination_preview( delta );
}

void vehicle_turning_assist( ccb::sim::WorldRuntime &wr )
{
    require_host( wr ).vehicle_turning_assist();
}

bool is_vehicle_guidance( const ccb::sim::WorldRuntime &wr )
{
    return require_const_host( wr ).vehicle_guidance;
}

void toggle_vehicle_guidance( ccb::sim::WorldRuntime &wr )
{
    ::game &host = require_host( wr );
    host.vehicle_guidance = !host.vehicle_guidance;
}

void set_first_redraw_since_waiting_started( ccb::sim::WorldRuntime &wr, const bool val )
{
    host_access::set_first_redraw_since_waiting_started( require_host( wr ), val );
}

bool step_headless_turn( ccb::sim::WorldRuntime &wr, const bool process_avatar_activities )
{
    return require_host( wr ).step_headless_turn( process_avatar_activities );
}

} // namespace ccb::domains::game