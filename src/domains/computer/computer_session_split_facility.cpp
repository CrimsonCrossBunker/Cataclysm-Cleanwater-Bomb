#include "domains/computer/computer_session.h"
#include "sim/prompts/inventory_prompt_port.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/computer/computer_fsm.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/map/flood_fill.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/input_enums.h"
#include "domains/items/item_location.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/map/line.h"
#include "domains/systems/localized_comparator.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/prompts/prompt_port_registry.h"
#include "domains/computer/computer_session_split_internal.h"

static const efftype_id effect_amigara( "amigara" );
static const furn_str_id furn_f_console_broken( "f_console_broken" );
static const furn_str_id furn_f_rubble_rock( "f_rubble_rock" );
static const itype_id itype_c4( "c4" );
static const itype_id itype_cobalt_60( "cobalt_60" );
static const itype_id itype_mininuke( "mininuke" );
static const itype_id itype_mininuke_act( "mininuke_act" );
static const itype_id itype_sarcophagus_access_code( "sarcophagus_access_code" );
static const itype_id itype_usb_drive( "usb_drive" );
static const mtype_id mon_manhack( "mon_manhack" );
static const mtype_id mon_secubot( "mon_secubot" );
static const ter_str_id ter_t_concrete( "t_concrete" );
static const ter_str_id ter_t_elevator( "t_elevator" );
static const ter_str_id ter_t_elevator_control( "t_elevator_control" );
static const ter_str_id ter_t_elevator_control_off( "t_elevator_control_off" );
static const ter_str_id ter_t_floor_blue( "t_floor_blue" );
static const ter_str_id ter_t_floor_green( "t_floor_green" );
static const ter_str_id ter_t_floor_red( "t_floor_red" );
static const ter_str_id ter_t_grate( "t_grate" );
static const ter_str_id ter_t_rad_platform( "t_rad_platform" );
static const ter_str_id ter_t_reinforced_glass_shutter( "t_reinforced_glass_shutter" );
static const ter_str_id ter_t_reinforced_glass_shutter_open( "t_reinforced_glass_shutter_open" );
static const ter_str_id ter_t_sewage( "t_sewage" );
static const ter_str_id ter_t_sewage_pipe( "t_sewage_pipe" );
static const ter_str_id ter_t_sewage_pump( "t_sewage_pump" );
static const ter_str_id ter_t_vat( "t_vat" );
static const ter_str_id ter_t_wall_glass( "t_wall_glass" );
static const ter_str_id ter_t_water_pool( "t_water_pool" );

void computer_session::action_srcf_seal( map &here, Character &you )
{
    if( you.world() != nullptr && you.world()->events() != nullptr ) {
        you.world()->events()->send<event_type::seals_hazardous_material_sarcophagus>();
    }
    print_line( _( "Charges Detonated" ) );
    print_line( _( "Backup Generator Power Failing" ) );
    print_line( _( "Evacuate Immediately" ) );
    ccb::sim::messages::push( you.world(),  m_warning, _( "Evacuate Immediately!" ) );
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        const ter_id &t = here.ter( p );
        if( t == ter_t_elevator || t == ter_t_vat ) {
            here.make_rubble( p, furn_f_rubble_rock, true );
            explosion_handler::explosion( &you, &here, p, 40, 0.7, true );
        } else if( t == ter_t_wall_glass || t == ter_t_sewage_pipe ||
                   t == ter_t_sewage || t == ter_t_grate ) {
            here.make_rubble( p, furn_f_rubble_rock, true );
        } else if( t == ter_t_sewage_pump ) {
            here.make_rubble( p, furn_f_rubble_rock, true );
            explosion_handler::explosion( &you, &here, p, 50, 0.7, true );
        }
    }
    comp.options.clear(); // Disable the terminal.
    activate_failure( COMPFAIL_SHUTDOWN, here, you );
}

void computer_session::action_srcf_elevator( map &here, Character &you )
{
    tripoint_bub_ms surface_elevator;
    tripoint_bub_ms underground_elevator;
    bool is_surface_elevator_on = false;
    bool is_surface_elevator_exist = false;
    bool is_underground_elevator_on = false;
    bool is_underground_elevator_exist = false;

    for( const tripoint_bub_ms &p : here.points_on_zlevel( 0 ) ) {
        const ter_id &t = here.ter( p );
        if( t == ter_t_elevator_control_off || t == ter_t_elevator_control ) {
            surface_elevator = p;
            is_surface_elevator_on = t == ter_t_elevator_control;
            is_surface_elevator_exist = true;
        }
    }
    for( const tripoint_bub_ms &p : here.points_on_zlevel( -2 ) ) {
        const ter_id &t = here.ter( p );
        if( t == ter_t_elevator_control_off || t == ter_t_elevator_control ) {
            underground_elevator = p;
            is_underground_elevator_on = t == ter_t_elevator_control;
            is_underground_elevator_exist = true;
        }
    }

    //If some are destroyed
    if( !is_surface_elevator_exist || !is_underground_elevator_exist ) {
        reset_terminal();
        print_error(
            _( "\nElevator control network unreachable!\n\n" ) );
    }

    //If both are disabled try to enable
    else if( !is_surface_elevator_on && !is_underground_elevator_on ) {
        if( !you.has_amount( itype_sarcophagus_access_code, 1 ) ) {
            print_error( _( "Access code required!\n\n" ) );
        } else {
            you.use_amount( itype_sarcophagus_access_code, 1 );
            here.ter_set( surface_elevator, ter_t_elevator_control );
            is_surface_elevator_on = true;
            here.ter_set( underground_elevator, ter_t_elevator_control );
            is_underground_elevator_on = true;
        }
    }

    //If only one is enabled, enable the other one. Fix for before this change
    else if( is_surface_elevator_on && !is_underground_elevator_on && is_underground_elevator_exist ) {
        here.ter_set( underground_elevator, ter_t_elevator_control );
        is_underground_elevator_on = true;
    }

    else if( is_underground_elevator_on && !is_surface_elevator_on && is_surface_elevator_exist ) {
        here.ter_set( surface_elevator, ter_t_elevator_control );
        is_surface_elevator_on = true;
    }

    //If the elevator is working
    if( is_surface_elevator_on && is_underground_elevator_on ) {
        reset_terminal();
        print_line(
            _( "\nPower:         Backup Only\nRadiation Level:  Very Dangerous\nOperational:   Overridden\n\n" ) );
    }

    query_any( _( "Press any key…" ) );
}

//irradiates food at ter_t_rad_platform, adds radiation
void computer_session::action_irradiator( map &here, Character &you )
{
    you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
    bool error = false;
    bool platform_exists = false;
    for( const tripoint_bub_ms &dest : here.points_in_radius( you.pos_bub(), 10 ) ) {
        if( here.ter( dest ) == ter_t_rad_platform ) {
            platform_exists = true;
            map_stack ms = here.i_at( dest );
            if( ms.empty() ) {
                print_error( _( "ERROR: Processing platform empty." ) );
            } else {
                you.mod_moves( -to_moves<int>( 3_seconds ) );
                for( auto it = ms.begin(); it != ms.end(); ++it ) {
                    // actual food processing
                    if( !ccb::domains::items::rotten( *(it) ) ) {
                        it->set_flag( flag_IRRADIATED );
                        time_duration rot_val = ccb::domains::items::get_rot( *(it) );
                        rot_val *= 0.25;
                        ccb::domains::items::set_rot( *(it),  rot_val );
                    }
                    // critical failure - radiation spike sets off electronic detonators
                    if( it->typeId() == itype_mininuke || it->typeId() == itype_mininuke_act ||
                        it->typeId() == itype_c4 ) {
                        explosion_handler::explosion( &you, &here, dest, 40 );
                        reset_terminal();
                        print_error( _( "WARNING [409]: Primary sensors offline!" ) );
                        print_error( _( "  >> Initialize secondary sensors: Geiger profiling…" ) );
                        print_error( _( "  >> Radiation spike detected!\n" ) );
                        print_error( _( "WARNING [912]: Catastrophic malfunction!  Contamination detected!" ) );
                        print_error( _( "EMERGENCY PROCEDURE [1]:  Evacuate.  Evacuate.  Evacuate.\n" ) );
                        sounds::sound( you.world(), you.pos_bub(), 30, sounds::sound_t::alarm, _( "an alarm sound!" ),
                                       false,
                                       "environment",
                                       "alarm" );
                        here.i_rem( dest, it );
                        here.make_rubble( dest );
                        ccb::domains::maps::propagate_field( here,  dest, fd_nuke_gas, 100, 3 );
                        ccb::domains::maps::translate_radius( here,  ter_t_water_pool, ter_t_sewage, 8.0, dest, true );
                        ccb::domains::maps::adjust_radiation( here,  dest, ccb::sim::random::range( you.world(),  50,
                                                              500 ) );
                        for( const tripoint_bub_ms &radorigin : here.points_in_radius( dest, 5 ) ) {
                            ccb::domains::maps::adjust_radiation( here,  radorigin, ccb::sim::random::range( you.world(),  50,
                                                                  500 ) / ( rl_dist( radorigin,
                                                                          dest ) > 0 ? rl_dist( radorigin, dest ) : 1 ) );
                        }
                        if( here.pl_sees( dest, 10 ) ) {
                            ccb::domains::character::irradiate( you,  rng_float( you.world(),  50,
                                                                250 ) / rl_dist( you.pos_bub(), dest ) );
                        } else {
                            ccb::domains::character::irradiate( you,  rng_float( you.world(),  20,
                                                                100 ) / rl_dist( you.pos_bub(), dest ) );
                        }
                        query_any( _( "EMERGENCY SHUTDOWN!  Press any key…" ) );
                        error = true;
                        comp.options.clear(); // Disable the terminal.
                        activate_failure( COMPFAIL_SHUTDOWN, here, you );
                        break;
                    }
                    ccb::domains::maps::adjust_radiation( here,  dest, ccb::sim::random::range( you.world(),  20,
                                                          50 ) );
                    for( const tripoint_bub_ms &radorigin : here.points_in_radius( dest, 5 ) ) {
                        ccb::domains::maps::adjust_radiation( here,  radorigin, ccb::sim::random::range( you.world(),  20,
                                                              50 ) / ( rl_dist( radorigin,
                                                                      dest ) > 0 ? rl_dist( radorigin, dest ) : 1 ) );
                    }
                    // if unshielded, rad source irradiates player directly, reduced by distance to source
                    if( here.pl_sees( dest, 10 ) ) {
                        ccb::domains::character::irradiate( you,  rng_float( you.world(),  5, 25 ) / rl_dist( you.pos_bub(),
                                                            dest ) );
                    }
                }
                if( !error && platform_exists ) {
                    print_error( _( "PROCESSING…  CYCLE COMPLETE." ) );
                    print_error( _( "GEIGER COUNTER @ PLATFORM: %d mSv/h." ), ccb::domains::maps::get_radiation( here,  dest ) );
                }
            }
        }
    }
    if( !platform_exists ) {
        print_error(
            _( "CRITICAL ERROR…  RADIATION PLATFORM UNRESPONSIVE.  COMPLY TO PROCEDURE RP_M_01_rev.03." ) );
    }
    if( !error ) {
        query_any( _( "Press any key…" ) );
    }
}

// geiger counter for irradiator, primary measurement at ter_t_rad_platform, secondary at player location
void computer_session::action_geiger( map &here, Character &you )
{
    you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
    tripoint_bub_ms platform;
    bool source_exists = false;
    int sum_rads = 0;
    int peak_rad = 0;
    int tiles_counted = 0;
    print_error( _( "RADIATION MEASUREMENTS:" ) );
    for( const tripoint_bub_ms &dest : here.points_in_radius( you.pos_bub(), 10 ) ) {
        if( here.ter( dest ) == ter_t_rad_platform ) {
            source_exists = true;
            platform = dest;
        }
    }
    if( source_exists ) {
        for( const tripoint_bub_ms &dest : here.points_in_radius( platform, 3 ) ) {
            sum_rads += ccb::domains::maps::get_radiation( here,  dest );
            tiles_counted ++;
            if( ccb::domains::maps::get_radiation( here,  dest ) > peak_rad ) {
                peak_rad = ccb::domains::maps::get_radiation( here,  dest );
            }
            sum_rads += ccb::domains::maps::get_radiation( here,  platform );
            tiles_counted ++;
            if( ccb::domains::maps::get_radiation( here,  platform ) > peak_rad ) {
                peak_rad = ccb::domains::maps::get_radiation( here,  platform );
            }
        }
        print_error( _( "GEIGER COUNTER @ ZONE:… AVG %d mSv/h." ), sum_rads / tiles_counted );
        print_error( _( "GEIGER COUNTER @ ZONE:… MAX %d mSv/h." ), peak_rad );
        print_newline();
    }
    print_error( _( "GEIGER COUNTER @ CONSOLE:… %d mSv/h." ),
                 ccb::domains::maps::get_radiation( here,  you.pos_bub() ) );
    print_error( _( "PERSONAL DOSIMETRY:… %d mSv." ), you.get_rad() );
    print_newline();
    query_any( _( "Press any key…" ) );
}

// imitates item movement through conveyor belt through 3 different loading/unloading bays
// ensure only bay of each type in range
void computer_session::action_conveyor( map &here, Character &you )
{
    you.mod_moves( -to_moves<int>( 3_seconds ) );
    tripoint_bub_ms loading; // red tile = loading bay
    tripoint_bub_ms unloading; // green tile = unloading bay
    tripoint_bub_ms platform; // radiation platform = middle point
    bool l_exists = false;
    bool u_exists = false;
    bool p_exists = false;
    for( const tripoint_bub_ms &dest : here.points_in_radius( you.pos_bub(), 10 ) ) {
        const ter_id &t = here.ter( dest );
        if( t == ter_t_rad_platform ) {
            platform = dest;
            p_exists = true;
        } else if( t == ter_t_floor_red ) {
            loading = dest;
            l_exists = true;
        } else if( t == ter_t_floor_green ) {
            unloading = dest;
            u_exists = true;
        }
    }
    if( !l_exists || !p_exists || !u_exists ) {
        print_error( _( "Conveyor belt malfunction.  Consult maintenance team." ) );
        query_any( _( "Press any key…" ) );
        return;
    }
    map_stack items = here.i_at( platform );
    if( !items.empty() ) {
        print_line( _( "Moving items: PLATFORM --> UNLOADING BAY." ) );
    } else {
        print_line( _( "No items detected at: PLATFORM." ) );
    }
    for( const item &it : items ) {
        here.add_item_or_charges( unloading, it );
    }
    here.i_clear( platform );
    items = here.i_at( loading );
    if( !items.empty() ) {
        print_line( _( "Moving items: LOADING BAY --> PLATFORM." ) );
    } else {
        print_line( _( "No items detected at: LOADING BAY." ) );
    }
    for( const item &it : items ) {
        if( !it.made_of_from_type( phase_id::LIQUID ) ) {
            here.add_item_or_charges( platform, it );
        }
    }
    here.i_clear( loading );
    query_any( _( "Conveyor belt cycle complete.  Press any key…" ) );
}

// toggles reinforced glass shutters open->closed and closed->open depending on their current state
void computer_session::action_shutters( map &here, Character &you )
{
    you.mod_moves( -to_moves<int>( 3_seconds ) );
    ccb::domains::maps::translate_radius( here,  ter_t_reinforced_glass_shutter_open, ter_t_reinforced_glass_shutter,
                           8.0,
                           you.pos_bub(),
                           true, true );
    query_any( _( "Toggling shutters.  Press any key…" ) );
}

// extract radiation source material from irradiator
void computer_session::action_extract_rad_source( map &here, Character &you )
{
    const std::string prompt_msg = _( "Operation irreversible.  Extract radioactive material?" );
    if( ccb::sim::prompts::confirm_gameplay_yn(
            "computer_session::action_extract_rad_source", prompt_msg ) ) {
        you.mod_moves( -to_moves<int>( 3_seconds ) );
        tripoint_bub_ms platform;
        bool p_exists = false;
        for( const tripoint_bub_ms &dest : here.points_in_radius( you.pos_bub(), 10 ) ) {
            if( here.ter( dest ) == ter_t_rad_platform ) {
                platform = dest;
                p_exists = true;
            }
        }
        if( p_exists ) {
            here.spawn_item( platform, itype_cobalt_60, ccb::sim::random::range( you.world(),  8, 15 ) );
            ccb::domains::maps::translate_radius( here,  ter_t_rad_platform, ter_t_concrete, 8.0, you.pos_bub(), true );
            comp.remove_option( COMPACT_IRRADIATOR );
            comp.remove_option( COMPACT_EXTRACT_RAD_SOURCE );
            query_any( _( "Extraction sequence complete…  Press any key." ) );
        } else {
            query_any( _( "ERROR!  Radiation platform unresponsive…  Press any key." ) );
        }
    }
}

// remove shock vent fields; check for existing plutonium generators in radius
void computer_session::action_deactivate_shock_vent( map &here, Character &you )
{
    you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
    bool has_vent = false;
    for( const tripoint_bub_ms &dest : here.points_in_radius( you.pos_bub(), 10 ) ) {
        if( here.get_field( dest, fd_shock_vent ) != nullptr ) {
            has_vent = true;
        }
        here.remove_field( dest, fd_shock_vent );
    }
    print_line( _( "Initiating POWER-DIAG ver.2.34…" ) );
    if( has_vent ) {
        print_error( _( "Short circuit detected!" ) );
        print_error( _( "Short circuit rerouted." ) );
        print_error( _( "Fuse reset." ) );
        print_error( _( "Ground re-enabled." ) );
    } else {
        print_line( _( "Internal power lines status: 85%% OFFLINE.  Reason: DAMAGED." ) );
    }
    print_line(
        _( "External power lines status: 100%% OFFLINE.  Reason: NO EXTERNAL POWER DETECTED." ) );
    print_line( _( "Backup power status: STANDBY MODE." ) );
    query_any( _( "Press any key…" ) );
}

void computer_session::activate_random_failure( map &here, Character &you )
{
    comp.next_attempt = calendar::now( here.world() ) + 45_minutes;
    static const computer_failure default_failure( COMPFAIL_SHUTDOWN );
    const computer_failure &fail = random_entry( you.world(),  comp.failures, default_failure );
    activate_failure( fail.type, here, you );
}

const std::map<computer_failure_type, void( computer_session::* )( map &, Character & )>
computer_session::computer_failure_functions = {
    { COMPFAIL_ALARM, &computer_session::failure_alarm },
    { COMPFAIL_AMIGARA, &computer_session::failure_amigara },
    { COMPFAIL_DAMAGE, &computer_session::failure_damage },
    { COMPFAIL_DESTROY_DATA, &computer_session::failure_destroy_data },
    { COMPFAIL_MANHACKS, &computer_session::failure_manhacks },
    { COMPFAIL_PUMP_EXPLODE, &computer_session::failure_pump_explode },
    { COMPFAIL_PUMP_LEAK, &computer_session::failure_pump_leak },
    { COMPFAIL_SECUBOTS, &computer_session::failure_secubots },
    { COMPFAIL_SHUTDOWN, &computer_session::failure_shutdown },
};

void computer_session::activate_failure( computer_failure_type fail, map &here, Character &you )
{
    const auto it = computer_failure_functions.find( fail );
    if( it != computer_failure_functions.end() ) {
        ( this->*( it->second ) )( here, you );
    }
}

void computer_session::failure_shutdown( map &here, Character &you )
{
    bool found_tile = false;
    for( const tripoint_bub_ms &p : here.points_in_radius( you.pos_bub(), 1 ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_CONSOLE, p ) ) {
            here.furn_set( p, furn_f_console_broken );
            ccb::sim::messages::push( you.world(),  m_bad, _( "The console shuts down." ) );
            found_tile = true;
        }
    }
    if( found_tile ) {
        return;
    }
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        if( here.has_flag( ter_furn_flag::TFLAG_CONSOLE, p ) ) {
            here.furn_set( p, furn_f_console_broken );
            ccb::sim::messages::push( you.world(),  m_bad, _( "The console shuts down." ) );
        }
    }
}

void computer_session::failure_alarm( map & /*here*/, Character &you )
{
    if( you.world() != nullptr && you.world()->events() != nullptr ) {
        you.world()->events()->send<event_type::triggers_alarm>( you.getID() );
    }
    sounds::sound( you.world(), you.pos_bub(), 60, sounds::sound_t::alarm, _( "an alarm sound!" ),
                   false,
                   "environment",
                   "alarm" );
}

void computer_session::failure_manhacks( map &here, Character &you )
{
    int num_robots = ccb::sim::random::range( you.world(),  4, 8 );
    const tripoint_range<tripoint_bub_ms> range =
        here.points_in_radius( you.pos_bub(), 3 );
    ccb::sim::WorldRuntime *const wr = you.world() != nullptr ? you.world() : here.world();
    for( int i = 0; i < num_robots; i++ ) {
        if( wr != nullptr && ccb::domains::game::place_critter_within( *wr, mon_manhack, range ) ) {
            ccb::sim::messages::push( you.world(),  m_warning,
                                      _( "Manhacks drop from compartments in the ceiling." ) );
        }
    }
}

void computer_session::failure_secubots( map &here, Character &you )
{
    const tripoint_range<tripoint_bub_ms> range =
        here.points_in_radius( you.pos_bub(), 3 );
    ccb::sim::WorldRuntime *const wr = you.world() != nullptr ? you.world() : here.world();
    if( wr != nullptr && ccb::domains::game::place_critter_within( *wr, mon_secubot, range ) ) {
        ccb::sim::messages::push( you.world(),  m_warning,
                                  _( "A secubot emerges from a compartment in the floor." ) );
    }
}

void computer_session::failure_damage( map & /*here*/, Character &you )
{
    ccb::sim::messages::push( you.world(),  m_neutral, _( "The console shocks you." ) );
    if( you.is_elec_immune() ) {
        ccb::sim::messages::push( you.world(),  m_good, _( "You're protected from electric shocks." ) );
    } else {
        ccb::sim::messages::push( you.world(),  m_bad, _( "Your body is damaged by the electric shock!" ) );
        you.hurtall( ccb::sim::random::range( you.world(),  1, 10 ), nullptr );
    }
}

void computer_session::failure_pump_explode( map &here, Character &you )
{
    ccb::sim::messages::push( you.world(),  m_warning, _( "The pump explodes!" ) );
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        if( here.ter( p ) == ter_t_sewage_pump ) {
            here.make_rubble( p );
            explosion_handler::explosion( &you, &here, p, 10 );
        }
    }
}

void computer_session::failure_pump_leak( map &here, Character & /*you*/ )
{
    ccb::sim::messages::push( here.world(),  m_warning, _( "Sewage leaks!" ) );
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        if( here.ter( p ) != ter_t_sewage_pump ) {
            continue;
        }
        const int leak_size = ccb::sim::random::range( here.world(),  4, 10 );
        for( int i = 0; i < leak_size; i++ ) {
            std::vector<tripoint_bub_ms> next_move;
            if( here.passable( p + point::north ) ) {
                next_move.push_back( p + point::north );
            }
            if( here.passable( p + point::east ) ) {
                next_move.push_back( p + point::east );
            }
            if( here.passable( p + point::south ) ) {
                next_move.push_back( p + point::south );
            }
            if( here.passable( p + point::west ) ) {
                next_move.push_back( p + point::west );
            }
            if( next_move.empty() ) {
                break;
            }
            here.ter_set( random_entry( here.world(),  next_move ), ter_t_sewage );
        }
    }
}

void computer_session::failure_amigara( map &here, Character &you )
{
    if( here.world() != nullptr && here.world()->timed_events() != nullptr ) {
        here.world()->timed_events()->add(
            timed_event_type::AMIGARA, calendar::now( here.world() ) + 30_seconds );
    }
    you.add_effect( effect_amigara, 2_minutes );
    explosion_handler::explosion( &you, &here,
                                  tripoint_bub_ms( ccb::sim::random::range( you.world(),  0, MAPSIZE_X ),
                                          ccb::sim::random::range( you.world(),  0, MAPSIZE_Y ), here.get_abs_sub().z() ), 10, 0.7, false,
                                  10 );
    explosion_handler::explosion( &you, &here,
                                  tripoint_bub_ms( ccb::sim::random::range( you.world(),  0, MAPSIZE_X ),
                                          ccb::sim::random::range( you.world(),  0, MAPSIZE_Y ), here.get_abs_sub().z() ), 10, 0.7, false,
                                  10 );
    comp.remove_option( COMPACT_AMIGARA_START );
}

void computer_session::failure_destroy_data( map &here, Character &you )
{
    print_error( _( "ERROR: ACCESSING DATA MALFUNCTION" ) );
    for( const tripoint_bub_ms &p : here.points_in_radius( you.pos_bub(), 2 ) ) {
        if( here.ter( p ) == ter_t_floor_blue ) {
            map_stack items = here.i_at( p );
            if( items.empty() ) {
                print_error( _( "ERROR: Please place memory bank in scan area." ) );
            } else if( items.size() > 1 ) {
                print_error( _( "ERROR: Please only scan one item at a time." ) );
            } else if( items.only_item().typeId() != itype_usb_drive ) {
                print_error( _( "ERROR: Memory bank destroyed or not present." ) );
            } else if( items.only_item().empty() ) {
                print_error( _( "ERROR: Memory bank is empty." ) );
            } else {
                print_error( _( "ERROR: Data bank destroyed." ) );
                here.i_clear( p );
            }
        }
    }
    query_any();
}
