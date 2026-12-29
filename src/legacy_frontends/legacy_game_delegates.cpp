#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/inventory_action_ui.h"

#include "domains/game/world_ops.h"
#include "domains/savegame/savegame.h"

namespace dgame = ccb::domains::game;

void game::bind_local_player_control()
{
    dgame::bind_local_player_control( runtime() );
}
bool game::step_headless_turn( bool process_avatar_activities )
{
    return dgame::step_headless_turn( runtime(), process_avatar_activities );
}
void game::simulate_turn_prefix()
{
    dgame::simulate_turn_prefix( runtime() );
}
void game::simulate_turn_suffix()
{
    dgame::simulate_turn_suffix( runtime() );
}
void game::load_static_data()
{
    dgame::load_static_data( runtime() );
}
void game::load_core_data()
{
    dgame::load_core_data( runtime() );
}
bool game::is_core_data_loaded() const
{
    return dgame::is_core_data_loaded( runtime() );
}
bool game::check_mod_data( const std::vector<mod_id> &opts )
{
    return dgame::check_mod_data( runtime(), opts );
}
void game::load_world_modfiles()
{
    dgame::load_world_modfiles( runtime() );
}
void game::load_packs( const std::string &msg, const std::vector<mod_id> &packs )
{
    dgame::load_packs( runtime(), msg, packs );
}
bool game::setup()
{
    return dgame::setup( runtime() );
}
void game::reset_game_state()
{
    mid_step_render_state_.reset();
    snapshot_throttled_pending_ = false;
    last_mid_step_snapshot_pub_ = {};
    bump_render_state_revision();
    dgame::reset_game_state( runtime() );
}
bool game::reload_active_save( const save_t &save_file )
{
    return dgame::reload_active_save( runtime(), save_file );
}
void game::serialize_json( std::ostream &fout )
{
    dgame::serialize_json( runtime(), fout );
}
void game::unserialize( std::istream &fin, const cata_path &path )
{
    dgame::unserialize( runtime(), fin, path );
}
void game::unserialize( std::string fin )
{
    dgame::unserialize( runtime(), std::move( fin ) );
}
void game::unserialize_dimension_data( const cata_path &file_name, std::istream &fin )
{
    dgame::unserialize_dimension_data( runtime(), file_name, fin );
}
void game::unserialize_dimension_data( const JsonValue &jv )
{
    dgame::unserialize_dimension_data( runtime(), jv );
}
void game::unserialize_master( const cata_path &file_name, std::istream &fin )
{
    dgame::unserialize_master( runtime(), file_name, fin );
}
void game::unserialize_master( const JsonValue &jv )
{
    dgame::unserialize_master( runtime(), jv );
}
bool game::save()
{
    ccb::legacy_frontends::flush_deferred_options_save( true );
    return dgame::save( runtime() );
}
std::vector<std::string> game::list_active_saves()
{
    return dgame::list_active_saves( runtime() );
}
void game::write_memorial_file( std::string sLastWords )
{
    dgame::write_memorial_file( runtime(), std::move( sLastWords ) );
}
void game::start_calendar()
{
    dgame::start_calendar( runtime() );
}
void game::try_activate_zone_sort_viewport()
{
    dgame::try_activate_zone_sort_viewport( runtime() );
}
void game::init_draw_async_anim_curses( const tripoint_bub_ms &p, const std::string &ncstr,
                                        const nc_color &nccol )
{
    dgame::init_draw_async_anim_curses( runtime(), p, ncstr, nccol );
}
bool game::void_async_anim_curses()
{
    return dgame::void_async_anim_curses( runtime() );
}
void game::init_draw_blink_curses( const tripoint_bub_ms &p, const std::string &ncstr,
                                   const nc_color &nccol )
{
    dgame::init_draw_blink_curses( runtime(), p, ncstr, nccol );
}
void game::void_blink_curses()
{
    dgame::void_blink_curses( runtime() );
}
bool game::has_blink_curses()
{
    return dgame::has_blink_curses( runtime() );
}
std::optional<tripoint_rel_ms> game::get_veh_dir_indicator_location( bool next ) const
{
    return dgame::get_veh_dir_indicator_location( runtime(), next );
}
void game::vertical_move( Character &who, int z, bool force, bool peeking,
                          const vertical_move_choices *choices )
{
    dgame::vertical_move( runtime(), who, z, force, peeking, choices );
}
void game::start_hauling( const tripoint_bub_ms &pos )
{
    dgame::start_hauling( runtime(), pos );
}
void game::start_hauling( Character &who, const tripoint_bub_ms &pos )
{
    dgame::start_hauling( runtime(), who, pos );
}
bool game::travel_to_dimension( dimension_id dimension_destination,
                                const std::vector<npc *> &npc_travellers, const std::vector<item_location> &item_travellers,
                                std::optional<tripoint_bub_ms> item_travellers_location, vehicle *veh )
{
    return dgame::travel_to_dimension( runtime(), std::move( dimension_destination ), npc_travellers,
                                       item_travellers, item_travellers_location, veh );
}
std::optional<tripoint_bub_ms> game::find_stairs( const map &mp, int z_after,
        const tripoint_bub_ms &pos )
{
    return dgame::find_stairs( runtime(), mp, z_after, pos );
}
std::optional<tripoint_bub_ms> game::find_or_make_stairs( map &mp, int z_after, bool &rope_ladder,
        bool peeking, const tripoint_bub_ms &pos )
{
    return dgame::find_or_make_stairs( runtime(), mp, z_after, rope_ladder, peeking, pos );
}
std::optional<tripoint_bub_ms> game::find_or_make_stairs( Character &who, map &mp, int z_after,
        bool &rope_ladder, bool peeking, const tripoint_bub_ms &pos, const vertical_move_choices *choices )
{
    return dgame::find_or_make_stairs( runtime(), who, mp, z_after, rope_ladder, peeking, pos,
                                       choices );
}
std::optional<tripoint_bub_ms> game::point_selection_menu( const std::vector<tripoint_bub_ms> &pts,
        bool up )
{
    return dgame::point_selection_menu( runtime(), pts, up );
}
bool game::vertical_shift( int z_after )
{
    return dgame::vertical_shift( runtime(), z_after );
}
void game::vertical_notes( int z_before, int z_after )
{
    dgame::vertical_notes( runtime(), z_before, z_after );
}
void game::use_computer( const tripoint_bub_ms &p )
{
    dgame::use_computer( runtime(), p );
}
monster *game::place_critter_at( const mtype_id &id, const tripoint_bub_ms &p )
{
    return dgame::place_critter_at( runtime(), id, p );
}
monster *game::place_critter_at( const shared_ptr_fast<monster> &mon, const tripoint_bub_ms &p )
{
    return dgame::place_critter_at( runtime(), mon, p );
}
monster *game::place_critter_around( const mtype_id &id, const tripoint_bub_ms &center,
                                     int radius )
{
    return dgame::place_critter_around( runtime(), id, center, radius );
}
monster *game::place_critter_around( const shared_ptr_fast<monster> &mon,
                                     const tripoint_bub_ms &center, int radius, bool forced )
{
    return dgame::place_critter_around( runtime(), mon, center, radius, forced );
}
monster *game::place_critter_within( const mtype_id &id,
                                     const tripoint_range<tripoint_bub_ms> &range )
{
    return dgame::place_critter_within( runtime(), id, range );
}
monster *game::place_critter_within( const shared_ptr_fast<monster> &mon,
                                     const tripoint_range<tripoint_bub_ms> &range )
{
    return dgame::place_critter_within( runtime(), mon, range );
}
monster *game::place_critter_at_or_within( const shared_ptr_fast<monster> &mon, map *here,
        const tripoint_bub_ms &center, const tripoint_range<tripoint_bub_ms> &range )
{
    return dgame::place_critter_at_or_within( runtime(), mon, here, center, range );
}
size_t game::num_creatures() const
{
    return dgame::num_creatures( runtime() );
}
bool game::update_zombie_pos( const monster &critter, const tripoint_abs_ms &old_pos,
                              const tripoint_abs_ms &new_pos )
{
    return dgame::update_zombie_pos( runtime(), critter, old_pos, new_pos );
}
void game::remove_zombie( const monster &critter )
{
    dgame::remove_zombie( runtime(), critter );
}
void game::clear_zombies()
{
    dgame::clear_zombies( runtime() );
}
bool game::spawn_hallucination( const tripoint_bub_ms &p )
{
    return dgame::spawn_hallucination( runtime(), p );
}
bool game::spawn_hallucination( const tripoint_bub_ms &p, const mtype_id &mt,
                                std::optional<time_duration> lifespan )
{
    return dgame::spawn_hallucination( runtime(), p, mt, lifespan );
}
bool game::spawn_npc( const tripoint_bub_ms &p, const string_id<npc_template> &npc_class,
                      std::string &unique_id, std::vector<trait_id> &traits, std::optional<time_duration> lifespan )
{
    return dgame::spawn_npc( runtime(), p, npc_class, unique_id, traits, lifespan );
}
bool game::find_nearby_spawn_point( const tripoint_bub_ms &target, const mtype_id &mt,
                                    int min_radius, int max_radius, tripoint_bub_ms &point, bool outdoor_only, bool indoor_only,
                                    bool open_air_allowed )
{
    return dgame::find_nearby_spawn_point( runtime(), target, mt, min_radius, max_radius, point,
                                           outdoor_only, indoor_only, open_air_allowed );
}
bool game::find_nearby_spawn_point( const tripoint_bub_ms &target, int min_radius, int max_radius,
                                    tripoint_bub_ms &point, bool outdoor_only, bool indoor_only, bool open_air_allowed )
{
    return dgame::find_nearby_spawn_point( runtime(), target, min_radius, max_radius, point,
                                           outdoor_only, indoor_only, open_air_allowed );
}
bool game::swap_critters( Creature &a, Creature &b )
{
    return dgame::swap_critters( runtime(), a, b );
}
bool game::is_empty( const tripoint_bub_ms &p )
{
    return dgame::is_empty( runtime(), p );
}
bool game::is_empty( map *here, const tripoint_abs_ms &p )
{
    return dgame::is_empty( runtime(), here, p );
}
bool game::is_in_sunlight( const tripoint_bub_ms &p )
{
    return dgame::is_in_sunlight( runtime(), p );
}
bool game::is_in_sunlight( map *here, const tripoint_bub_ms &p )
{
    return dgame::is_in_sunlight( runtime(), here, p );
}
bool game::is_sheltered( const tripoint_bub_ms &p )
{
    return dgame::is_sheltered( runtime(), p );
}
bool game::is_sheltered( map *here, const tripoint_bub_ms &p )
{
    return dgame::is_sheltered( runtime(), here, p );
}
bool game::revive_corpse( const tripoint_bub_ms &p, item &it )
{
    return dgame::revive_corpse( runtime(), p, it );
}
bool game::revive_corpse( const tripoint_bub_ms &p, item &it, int radius )
{
    return dgame::revive_corpse( runtime(), p, it, radius );
}
void game::assign_revive_form( item &it, tripoint_bub_ms p )
{
    dgame::assign_revive_form( runtime(), it, p );
}
void game::save_cyborg( item *cyborg, const tripoint_bub_ms &couch_pos, Character &installer )
{
    dgame::save_cyborg( runtime(), cyborg, couch_pos, installer );
}
bool game::cancel_activity_query( const std::string &text )
{
    return dgame::cancel_activity_query( runtime(), text );
}
bool game::cancel_activity_or_ignore_query( distraction_type type, const std::string &text )
{
    return dgame::cancel_activity_or_ignore_query( runtime(), type, text );
}
bool game::portal_storm_query( distraction_type type, const std::string &text )
{
    return dgame::portal_storm_query( runtime(), type, text );
}
void game::moving_vehicle_dismount( const tripoint_bub_ms &dest_loc )
{
    dgame::moving_vehicle_dismount( runtime(), dest_loc );
}
void game::moving_vehicle_dismount( Character &who, const tripoint_bub_ms &dest_loc )
{
    dgame::moving_vehicle_dismount( runtime(), who, dest_loc );
}
vehicle *game::remoteveh()
{
    return dgame::remoteveh( runtime() );
}
void game::setremoteveh( vehicle *veh )
{
    dgame::setremoteveh( runtime(), veh );
}
int game::assign_mission_id()
{
    return dgame::assign_mission_id( runtime() );
}
npc *game::find_npc( character_id id )
{
    return dgame::find_npc( runtime(), id );
}
npc *game::find_npc_by_unique_id( const std::string &unique_id )
{
    return dgame::find_npc_by_unique_id( runtime(), unique_id );
}
void game::load_npcs()
{
    dgame::load_npcs( runtime() );
}
void game::load_npcs( map *here )
{
    dgame::load_npcs( runtime(), here );
}
void game::unload_creatures_outside_resident_maps()
{
    dgame::unload_creatures_outside_resident_maps( runtime() );
}
void game::on_witness_theft( const item &target )
{
    dgame::on_witness_theft( runtime(), target );
}
void game::on_witness_theft( const item &target, Character &p )
{
    dgame::on_witness_theft( runtime(), target, p );
}
void game::reload_npcs()
{
    dgame::reload_npcs( runtime() );
}
void game::remove_npc( character_id const &id )
{
    dgame::remove_npc( runtime(), id );
}
const kill_statistics &game::get_kill_tracker() const
{
    return dgame::get_kill_tracker( runtime() );
}
void game::add_npc_follower( const character_id &id )
{
    dgame::add_npc_follower( runtime(), id );
}
void game::remove_npc_follower( const character_id &id )
{
    dgame::remove_npc_follower( runtime(), id );
}
std::set<character_id> game::get_follower_list()
{
    return dgame::get_follower_list( runtime() );
}
void game::validate_npc_followers()
{
    dgame::validate_npc_followers( runtime() );
}
void game::validate_mounted_npcs()
{
    dgame::validate_mounted_npcs( runtime() );
}
void game::validate_linked_vehicles()
{
    dgame::validate_linked_vehicles( runtime() );
}
void game::validate_camps()
{
    dgame::validate_camps( runtime() );
}
void game::catch_a_monster( monster *fish, const tripoint_bub_ms &pos, Character *p,
                            const time_duration &catch_duration )
{
    dgame::catch_a_monster( runtime(), fish, pos, p, catch_duration );
}
std::unordered_set<tripoint_abs_ms> game::get_fishable_locations_abs( int distance,
        const tripoint_bub_ms &fish_pos )
{
    return dgame::get_fishable_locations_abs( runtime(), distance, fish_pos );
}
std::unordered_set<tripoint_bub_ms> game::get_fishable_locations_bub( int distance,
        const tripoint_bub_ms &fish_pos )
{
    return dgame::get_fishable_locations_bub( runtime(), distance, fish_pos );
}
std::vector<monster *> game::get_fishable_monsters( std::unordered_set<tripoint_abs_ms>
        &fishable_locations )
{
    return dgame::get_fishable_monsters( runtime(), fishable_locations );
}
std::vector<monster *> game::get_fishable_monsters( std::unordered_set<tripoint_bub_ms>
        &fishable_locations )
{
    return dgame::get_fishable_monsters( runtime(), fishable_locations );
}
void game::water_affect_items( Character &ch ) const
{
    dgame::water_affect_items( runtime(), ch );
}
bool game::fling_creature( Creature *c, const units::angle &dir, float flvel, bool controlled,
                           bool intentional )
{
    return dgame::fling_creature( runtime(), c, dir, flvel, controlled, intentional );
}
float game::natural_light_level( int zlev ) const
{
    return dgame::natural_light_level( runtime(), zlev );
}
unsigned char game::light_level( int zlev ) const
{
    return dgame::light_level( runtime(), zlev );
}
void game::reset_light_level()
{
    dgame::reset_light_level( runtime() );
}
character_id game::assign_npc_id()
{
    return dgame::assign_npc_id( runtime() );
}
void game::observe_npc_id( character_id id )
{
    dgame::observe_npc_id( runtime(), id );
}
int64_t game::assign_item_uid()
{
    return dgame::assign_item_uid( runtime() );
}
int64_t game::assign_monster_uid()
{
    return dgame::assign_monster_uid( runtime() );
}
void game::observe_monster_uid( int64_t uid )
{
    dgame::observe_monster_uid( runtime(), uid );
}
int64_t game::assign_vehicle_uid()
{
    return dgame::assign_vehicle_uid( runtime() );
}
void game::observe_vehicle_uid( int64_t uid )
{
    dgame::observe_vehicle_uid( runtime(), uid );
}
int64_t game::assign_construction_uid()
{
    return dgame::assign_construction_uid( runtime() );
}
void game::observe_construction_uid( int64_t uid )
{
    dgame::observe_construction_uid( runtime(), uid );
}
Creature *game::is_hostile_nearby()
{
    return dgame::is_hostile_nearby( runtime() );
}
Creature *game::is_hostile_very_close( bool dangerous )
{
    return dgame::is_hostile_very_close( runtime(), dangerous );
}
field_entry *game::is_in_dangerous_field()
{
    return dgame::is_in_dangerous_field( runtime() );
}
point_rel_sm game::update_map( Character &p, bool z_level_changed )
{
    return dgame::update_map( runtime(), p, z_level_changed );
}
point_rel_sm game::update_map( int &x, int &y, bool z_level_changed )
{
    return dgame::update_map( runtime(), x, y, z_level_changed );
}
void game::update_overmap_seen()
{
    dgame::update_overmap_seen( runtime() );
}
void game::peek()
{
    dgame::peek( runtime() );
}
void game::peek( const tripoint_bub_ms &p )
{
    dgame::peek( runtime(), p );
}
look_around_result game::look_from( const tripoint_bub_ms &p, bool standing, int z_range )
{
    return dgame::look_from( runtime(), p, standing, z_range );
}
bool game::apply_view_action( const view_action &selection )
{
    return dgame::apply_view_action( runtime(), selection );
}
std::optional<tripoint_bub_ms> game::look_debug()
{
    return dgame::look_debug( runtime() );
}
bool game::check_zone( const zone_type_id &type, const tripoint_bub_ms &where ) const
{
    return dgame::check_zone( runtime(), type, where );
}
bool game::check_near_zone( const zone_type_id &type, const tripoint_bub_ms &where ) const
{
    return dgame::check_near_zone( runtime(), type, where );
}
bool game::is_zones_manager_open() const
{
    return dgame::is_zones_manager_open( runtime() );
}
std::optional<std::vector<tripoint_bub_ms>> game::safe_route_to( Character &who,
        const tripoint_bub_ms &target, int threshold,
        const std::function<void( const std::string &msg )> &report, bool observed_destination ) const
{
    return dgame::safe_route_to( runtime(), who, target, threshold, report, observed_destination );
}
bool game::has_gametype() const
{
    return dgame::has_gametype( runtime() );
}
special_game_type game::gametype() const
{
    return dgame::gametype( runtime() );
}
void game::toggle_language_to_en()
{
    dgame::toggle_language_to_en( runtime() );
}
void game::load_map( const tripoint_abs_sm &pos_sm, bool pump_events )
{
    dgame::load_map( runtime(), pos_sm, pump_events );
}
void game::legacy_migrate_npctalk_var_prefix( global_variables::impl_t &map_of_vars )
{
    dgame::legacy_migrate_npctalk_var_prefix( map_of_vars );
}
overmap &game::get_cur_om() const
{
    return dgame::get_cur_om( runtime() );
}
std::vector<npc *> game::allies()
{
    return dgame::allies( runtime() );
}
void game::set_driving_view_offset( const point_rel_ms &p )
{
    dgame::set_driving_view_offset( runtime(), p );
}
void game::calc_driving_offset( vehicle *veh )
{
    dgame::calc_driving_offset( runtime(), veh );
}
void game::open_gate( const tripoint_bub_ms &p )
{
    dgame::open_gate( runtime(), p );
}
void game::knockback( const tripoint_bub_ms &s, const tripoint_bub_ms &t, int force, int stun,
                      int dam_mult )
{
    dgame::knockback( runtime(), s, t, force, stun, dam_mult );
}
void game::knockback( std::vector<tripoint_bub_ms> &traj, int stun, int dam_mult )
{
    dgame::knockback( runtime(), traj, stun, dam_mult );
}
void game::vehicle_turning_assist()
{
    dgame::vehicle_turning_assist( runtime() );
}
bool game::check_safe_mode_allowed( bool repeat_safe_mode_warnings )
{
    return dgame::check_safe_mode_allowed( runtime(), repeat_safe_mode_warnings );
}
void game::set_safe_mode( safe_mode_type mode )
{
    dgame::set_safe_mode( runtime(), mode );
}
void game::exam_appliance( vehicle &veh, const point_rel_ms &cp )
{
    dgame::exam_appliance( runtime(), veh, cp );
}
void game::exam_vehicle( vehicle &veh, const point_rel_ms &cp, int deck )
{
    dgame::exam_vehicle( runtime(), veh, cp, deck );
}
bool game::load( const std::string &world )
{
    return dgame::load( runtime(), world );
}
bool game::load( const save_t &name )
{
    return dgame::load( runtime(), name );
}
void game::load_master()
{
    dgame::load_master( runtime() );
}
bool game::npc_menu( npc &who )
{
    return dgame::npc_menu( runtime(), who );
}
bool game::phasing_move( const tripoint_bub_ms &dest, bool via_ramp )
{
    return dgame::phasing_move( runtime(), dest, via_ramp );
}
bool game::phasing_move( Character &who, const tripoint_bub_ms &dest, bool via_ramp )
{
    return dgame::phasing_move( runtime(), who, dest, via_ramp );
}
bool game::phasing_move_enchant( const tripoint_bub_ms &dest, int phase_distance )
{
    return dgame::phasing_move_enchant( runtime(), dest, phase_distance );
}
bool game::phasing_move_enchant( Character &who, const tripoint_bub_ms &dest, int phase_distance )
{
    return dgame::phasing_move_enchant( runtime(), who, dest, phase_distance );
}
bool game::can_move_furniture( tripoint_bub_ms fdest, const tripoint_rel_ms &dp )
{
    return dgame::can_move_furniture( runtime(), fdest, dp );
}
bool game::can_move_furniture( Character &who, tripoint_bub_ms fdest, const tripoint_rel_ms &dp )
{
    return dgame::can_move_furniture( runtime(), who, fdest, dp );
}
bool game::walk_move( const tripoint_bub_ms &dest, bool via_ramp, bool furniture_move )
{
    return dgame::walk_move( runtime(), dest, via_ramp, furniture_move );
}
bool game::walk_move( Character &who, const tripoint_bub_ms &dest, bool via_ramp,
                      bool furniture_move, const walk_move_choices *choices )
{
    return dgame::walk_move( runtime(), who, dest, via_ramp, furniture_move, choices );
}
void game::on_move_effects()
{
    dgame::on_move_effects( runtime() );
}
void game::on_move_effects( Character &who )
{
    dgame::on_move_effects( runtime(), who );
}
bool game::warn_player_maybe_anger_local_faction( bool really_bad_offense,
        bool asking_for_public_goods ) const
{
    return dgame::warn_player_maybe_anger_local_faction( runtime(), really_bad_offense,
            asking_for_public_goods );
}
std::string game::local_faction_action_warning( Character &who, bool public_goods ) const
{
    return dgame::local_faction_action_warning( runtime(), who, public_goods );
}
bool game::warn_character_maybe_anger_local_faction( Character &who, bool really_bad_offense,
        bool public_goods, std::optional<bool> consent ) const
{
    return dgame::warn_character_maybe_anger_local_faction( runtime(), who, really_bad_offense,
            public_goods, consent );
}
int game::grabbed_furn_move_time( const tripoint_rel_ms &dp )
{
    return dgame::grabbed_furn_move_time( runtime(), dp );
}
int game::grabbed_furn_move_time( Character &who, const tripoint_rel_ms &dp )
{
    return dgame::grabbed_furn_move_time( runtime(), who, dp );
}
bool game::grabbed_furn_move( const tripoint_rel_ms &dp )
{
    return dgame::grabbed_furn_move( runtime(), dp );
}
bool game::grabbed_furn_move( Character &who, const tripoint_rel_ms &dp )
{
    return dgame::grabbed_furn_move( runtime(), who, dp );
}
void game::reload_wielded( bool prompt )
{
    dgame::reload_wielded( runtime(), prompt );
}
void game::reload_weapon( bool try_everything )
{
    dgame::reload_weapon( runtime(), try_everything );
}
void game::insert_item()
{
    ccb::legacy_frontends::menus::insert_item_interactive( *this );
}
void game::insert_item( drop_locations &targets )
{
    ccb::legacy_frontends::menus::insert_item_targets_interactive( *this, targets );
}
point_rel_sm game::place_player( const tripoint_bub_ms &dest, bool quick )
{
    return dgame::place_player( runtime(), dest, quick );
}
point_rel_sm game::place_character( Character &who, const tripoint_bub_ms &dest, bool quick )
{
    return dgame::place_character( runtime(), who, dest, quick );
}
void game::place_player_overmap( const tripoint_abs_omt &om_dest, bool move_player,
                                 bool debug_landing )
{
    dgame::place_player_overmap( runtime(), om_dest, move_player, debug_landing );
}
void game::perhaps_add_random_npc( bool ignore_spawn_timers_and_rates )
{
    dgame::perhaps_add_random_npc( runtime(), ignore_spawn_timers_and_rates );
}
void game::display_om_pathfinding_progress( size_t open_set, size_t known_size )
{
    dgame::display_om_pathfinding_progress( open_set, known_size );
}
void game::mon_info_update()
{
    dgame::mon_info_update( runtime() );
}
void game::cleanup_dead()
{
    dgame::cleanup_dead( runtime() );
}
bool game::is_dangerous_tile( const tripoint_bub_ms &dest_loc ) const
{
    return dgame::is_dangerous_tile( runtime(), dest_loc );
}
std::vector<std::string> game::get_dangerous_tile( const tripoint_bub_ms &dest_loc,
        size_t max ) const
{
    return dgame::get_dangerous_tile( runtime(), dest_loc, max );
}
std::vector<std::string> game::get_dangerous_tile( const Character &who,
        const tripoint_bub_ms &dest_loc, size_t max ) const
{
    return dgame::get_dangerous_tile( runtime(), who, dest_loc, max );
}
bool game::prompt_dangerous_tile( Character &who, const tripoint_bub_ms &dest_loc,
                                  std::vector<std::string> *harmful_stuff ) const
{
    return dgame::prompt_dangerous_tile( runtime(), who, dest_loc, harmful_stuff );
}
bool game::prompt_dangerous_tile( const tripoint_bub_ms &dest_loc,
                                  std::vector<std::string> *harmful_stuff ) const
{
    return dgame::prompt_dangerous_tile( runtime(), dest_loc, harmful_stuff );
}
bool game::queue_contextual_actions( const tripoint_bub_ms &target,
                                     const std::vector<action_id> &actions )
{
    return dgame::queue_contextual_actions( runtime(), target, actions );
}
void game::execute_contextual_action( action_id action, const tripoint_bub_ms &target )
{
    dgame::execute_contextual_action( runtime(), action, target );
}
void game::pickup( const tripoint_bub_ms &p )
{
    ccb::legacy_frontends::menus::pickup_tile_interactive( *this, p );
}
void game::chat( const std::optional<tripoint_bub_ms> &p )
{
    dgame::chat( runtime(), p );
}
void game::despawn_monster( monster &critter )
{
    dgame::despawn_monster( runtime(), critter );
}
void game::despawn_nonlocal_monsters()
{
    dgame::despawn_nonlocal_monsters( runtime() );
}
bool game::disable_robot( const tripoint_bub_ms &p )
{
    return dgame::disable_robot( runtime(), p );
}
void game::quicksave( bool automatic )
{
    ccb::legacy_frontends::flush_deferred_options_save( true );
    dgame::quicksave( runtime(), automatic );
}
void game::save_pending_dimension_checkpoint()
{
    dgame::save_pending_dimension_checkpoint( runtime() );
}
void game::ensure_dimension_rollback_snapshot()
{
    dgame::ensure_dimension_rollback_snapshot( runtime() );
}
void game::discard_dimension_rollback_snapshot()
{
    dgame::discard_dimension_rollback_snapshot( runtime() );
}
void game::quickload()
{
    dgame::quickload( runtime() );
}
void game::snapshot_menu()
{
    dgame::snapshot_menu( runtime() );
}
void game::quit_to_last_snapshot()
{
    dgame::quit_to_last_snapshot( runtime() );
}
void game::display_visibility()
{
    dgame::display_visibility( runtime() );
}
void game::display_lighting()
{
    dgame::display_lighting( runtime() );
}
void game::update_unique_npc_location( const std::string &id, point_abs_om loc )
{
    dgame::update_unique_npc_location( runtime(), id, loc );
}
point_abs_om game::get_unique_npc_location( const std::string &id )
{
    return dgame::get_unique_npc_location( runtime(), id );
}
bool game::unique_npc_exists( const std::string &id )
{
    return dgame::unique_npc_exists( runtime(), id );
}
void game::unique_npc_despawn( const std::string &id )
{
    dgame::unique_npc_despawn( runtime(), id );
}
void game::display_toggle_overlay( action_id act )
{
    dgame::display_toggle_overlay( runtime(), act );
}
bool game::display_overlay_state( action_id act )
{
    return dgame::display_overlay_state( runtime(), act );
}
void game::toggle_debug_hour_timer()
{
    dgame::toggle_debug_hour_timer( runtime() );
}
void game::wait_popup_reset()
{
    dgame::wait_popup_reset( runtime() );
}
void game::shift_destination_preview( const point_rel_ms &delta )
{
    dgame::shift_destination_preview( runtime(), delta );
}
bool game::slip_down( climb_maneuver maneuver, climbing_aid_id aid, bool show_chance_messages )
{
    return dgame::slip_down( runtime(), maneuver, aid, show_chance_messages );
}
bool game::slip_down( Character &who, climb_maneuver maneuver, climbing_aid_id aid,
                      bool show_chance_messages )
{
    return dgame::slip_down( runtime(), who, maneuver, aid, show_chance_messages );
}
float game::slip_down_chance( climb_maneuver maneuver, climbing_aid_id aid,
                              bool show_chance_messages )
{
    return dgame::slip_down_chance( runtime(), maneuver, aid, show_chance_messages );
}
float game::slip_down_chance( const Character &who, climb_maneuver maneuver, climbing_aid_id aid,
                              bool show_chance_messages )
{
    return dgame::slip_down_chance( runtime(), who, maneuver, aid, show_chance_messages );
}
void game::climb_down( const tripoint_bub_ms &examp )
{
    dgame::climb_down( runtime(), examp );
}
bool game::climb_down_menu_pick( const tripoint_bub_ms &examp, int retval )
{
    return dgame::climb_down_menu_pick( runtime(), examp, retval );
}
void game::climb_down_using( const tripoint_bub_ms &examp, climbing_aid_id aid,
                             bool deploy_affordance )
{
    dgame::climb_down_using( runtime(), examp, aid, deploy_affordance );
}
bool game::can_climb_down_using( Character &who, const tripoint_bub_ms &examp,
                                 climbing_aid_id aid )
{
    return dgame::can_climb_down_using( runtime(), who, examp, aid );
}
std::optional<std::string> game::climb_down_prompt( Character &you, const tripoint_bub_ms &examp,
        climbing_aid_id aid )
{
    return dgame::climb_down_prompt( runtime(), you, examp, aid );
}
void game::climb_down_using( Character &you, const tripoint_bub_ms &examp, climbing_aid_id aid,
                             bool deploy_affordance, bool confirmed )
{
    dgame::climb_down_using( runtime(), you, examp, aid, deploy_affordance, confirmed );
}
pulp_data game::calculate_character_ability_to_pulp( const Character &you )
{
    return dgame::calculate_character_ability_to_pulp( runtime(), you );
}
pulp_data game::calculate_pulpability( const Character &you, const mtype &corpse_mtype )
{
    return dgame::calculate_pulpability( runtime(), you, corpse_mtype );
}
pulp_data game::calculate_pulpability( const Character &you, const mtype &corpse_mtype,
                                       pulp_data pd )
{
    return dgame::calculate_pulpability( runtime(), you, corpse_mtype, std::move( pd ) );
}
bool game::can_pulp_corpse( const Character &you, const mtype &corpse_mtype )
{
    return dgame::can_pulp_corpse( runtime(), you, corpse_mtype );
}
bool game::can_pulp_corpse( const pulp_data &pd )
{
    return dgame::can_pulp_corpse( runtime(), pd );
}
bool game::can_pulp_acid_corpse( const Character &you, const mtype &corpse_mtype )
{
    return dgame::can_pulp_acid_corpse( runtime(), you, corpse_mtype );
}
bool game::start_game()
{
    return dgame::start_game( runtime() );
}
void game::reload( item_location &loc, bool prompt, bool empty )
{
    dgame::reload( runtime(), loc, prompt, empty );
}
void game::drop_in_direction( const tripoint_bub_ms &pnt )
{
    ccb::legacy_frontends::menus::drop_in_direction_interactive( *this, pnt );
}
void game::unload_container( const std::optional<tripoint_bub_ms> &p )
{
    ccb::legacy_frontends::menus::unload_container_interactive( *this, p );
}
void game::pickup()
{
    ccb::legacy_frontends::menus::pickup_interactive( *this );
}
void game::pickup_all()
{
    ccb::legacy_frontends::menus::pickup_all_interactive( *this );
}
void game::butcher( const std::optional<tripoint_bub_ms> &p )
{
    dgame::butcher( runtime(), p );
}
void game::examine( const tripoint_bub_ms &p, bool with_pickup )
{
    dgame::examine( runtime(), p, with_pickup );
}
void game::examine( bool with_pickup )
{
    dgame::examine( runtime(), with_pickup );
}
std::string game::get_fire_fuel_string( const tripoint_bub_ms &examp ) const
{
    return dgame::get_fire_fuel_string( runtime(), examp );
}
void game::control_vehicle( const std::optional<tripoint_bub_ms> &p )
{
    dgame::control_vehicle( runtime(), p );
}
bool game::grabbed_veh_move( const tripoint_rel_ms &dp )
{
    return dgame::grabbed_veh_move( runtime(), dp );
}
bool game::grabbed_veh_move( Character &who, const tripoint_rel_ms &dp )
{
    return dgame::grabbed_veh_move( runtime(), who, dp );
}
bool game::grabbed_veh_move_stairs( const tripoint_rel_ms &dp )
{
    return dgame::grabbed_veh_move_stairs( runtime(), dp );
}
bool game::grabbed_veh_move_stairs( Character &who, const tripoint_rel_ms &dp )
{
    return dgame::grabbed_veh_move_stairs( runtime(), who, dp );
}
bool game::grabbed_veh_move_helper( const tripoint_rel_ms &dp, bool stairs_move )
{
    return dgame::grabbed_veh_move_helper( runtime(), dp, stairs_move );
}
bool game::grabbed_veh_move_helper( Character &who, const tripoint_rel_ms &dp, bool stairs_move )
{
    return dgame::grabbed_veh_move_helper( runtime(), who, dp, stairs_move );
}
bool game::grabbed_move( const tripoint_rel_ms &dp, bool via_ramp, bool stairs_move )
{
    return dgame::grabbed_move( runtime(), dp, via_ramp, stairs_move );
}
bool game::grabbed_move( Character &who, const tripoint_rel_ms &dp, bool via_ramp, bool stairs_move,
                         const walk_move_choices *choices )
{
    return dgame::grabbed_move( runtime(), who, dp, via_ramp, stairs_move, choices );
}
bool game::save_maps()
{
    return dgame::save_maps( runtime() );
}
bool game::save_factions_missions_npcs()
{
    return dgame::save_factions_missions_npcs( runtime() );
}
bool game::save_achievements()
{
    return dgame::save_achievements( runtime() );
}
void game::move_save_to_graveyard()
{
    dgame::move_save_to_graveyard( runtime() );
}
bool game::save_dimension_data()
{
    return dgame::save_dimension_data( runtime() );
}
bool game::load_dimension_data()
{
    return dgame::load_dimension_data( runtime() );
}
bool game::try_get_right_click_action( action_id &act, tripoint_bub_ms &mouse_target )
{
    return dgame::try_get_right_click_action( runtime(), act, mouse_target );
}
bool game::try_get_left_click_action( action_id &act, const tripoint_bub_ms &mouse_target )
{
    return dgame::try_get_left_click_action( runtime(), act, mouse_target );
}
bool game::is_game_over()
{
    return dgame::is_game_over( runtime() );
}
void game::bury_screen() const
{
    dgame::bury_screen( runtime() );
}
void game::death_screen()
{
    ccb::legacy_frontends::menus::run_with_interactive_choices( runtime(), [&]() {
        dgame::death_screen( runtime() );
    } );
}
#if defined(__ANDROID__)
void game::load_shortcuts( const cata_path &path )
{
    dgame::load_shortcuts( runtime(), path );
}
void game::save_shortcuts( std::ostream &fout )
{
    dgame::save_shortcuts( runtime(), fout );
}
#endif
