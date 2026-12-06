#include "computer_session.h"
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

#include "calendar.h"
#include "character.h"
#include "character_id.h"
#include "color.h"
#include "computer.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "domains/computer/computer_fsm.h"
#include "domains/game/world_ops.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field_type.h"
#include "flag.h"
#include "flood_fill.h"
#include "game_inventory.h"
#include "input_enums.h"
#include "item.h"
#include "item_location.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "line.h"
#include "localized_comparator.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "messages.h"
#include "mission.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pocket_type.h"
#include "point.h"
#include "ret_val.h"
#include "rng.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"
#include "sounds.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/prompts/prompt_port_registry.h"

static const efftype_id effect_amigara( "amigara" );

static const furn_str_id furn_f_console_broken( "f_console_broken" );
static const furn_str_id furn_f_counter( "f_counter" );
static const furn_str_id furn_f_rubble_rock( "f_rubble_rock" );

static const itype_id itype_black_box( "black_box" );
static const itype_id itype_black_box_transcript( "black_box_transcript" );
static const itype_id itype_c4( "c4" );
static const itype_id itype_cobalt_60( "cobalt_60" );
static const itype_id itype_mininuke( "mininuke" );
static const itype_id itype_mininuke_act( "mininuke_act" );
static const itype_id itype_radio_repeater_mod( "radio_repeater_mod" );
static const itype_id itype_sarcophagus_access_code( "sarcophagus_access_code" );
static const itype_id itype_sewage( "sewage" );
static const itype_id itype_usb_drive( "usb_drive" );

static const mission_type_id
mission_MISSION_OLD_GUARD_NEC_COMMO_2( "MISSION_OLD_GUARD_NEC_COMMO_2" );
static const mission_type_id
mission_MISSION_OLD_GUARD_NEC_COMMO_3( "MISSION_OLD_GUARD_NEC_COMMO_3" );
static const mission_type_id
mission_MISSION_OLD_GUARD_NEC_COMMO_4( "MISSION_OLD_GUARD_NEC_COMMO_4" );
static const mission_type_id mission_MISSION_OLD_GUARD_REPEATER( "MISSION_OLD_GUARD_REPEATER" );
static const mission_type_id
mission_MISSION_OLD_GUARD_REPEATER_BEGIN( "MISSION_OLD_GUARD_REPEATER_BEGIN" );
static const mission_type_id mission_MISSION_REACH_REFUGEE_CENTER( "MISSION_REACH_REFUGEE_CENTER" );

static const mtype_id mon_manhack( "mon_manhack" );
static const mtype_id mon_secubot( "mon_secubot" );

static const oter_type_str_id oter_type_sewer( "sewer" );
static const oter_type_str_id oter_type_subway( "subway" );

static const overmap_special_id overmap_special_Crater( "Crater" );

static const skill_id skill_computer( "computer" );

static const ter_str_id ter_t_concrete( "t_concrete" );
static const ter_str_id ter_t_concrete_wall( "t_concrete_wall" );
static const ter_str_id ter_t_door_metal_c( "t_door_metal_c" );
static const ter_str_id ter_t_door_metal_locked( "t_door_metal_locked" );
static const ter_str_id ter_t_elevator( "t_elevator" );
static const ter_str_id ter_t_elevator_control( "t_elevator_control" );
static const ter_str_id ter_t_elevator_control_off( "t_elevator_control_off" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_floor_blue( "t_floor_blue" );
static const ter_str_id ter_t_floor_green( "t_floor_green" );
static const ter_str_id ter_t_floor_red( "t_floor_red" );
static const ter_str_id ter_t_grate( "t_grate" );
static const ter_str_id ter_t_metal_floor( "t_metal_floor" );
static const ter_str_id ter_t_missile( "t_missile" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_rad_platform( "t_rad_platform" );
static const ter_str_id ter_t_radio_tower( "t_radio_tower" );
static const ter_str_id ter_t_reinforced_glass_lab( "t_reinforced_glass_lab" );
static const ter_str_id ter_t_reinforced_glass_shutter( "t_reinforced_glass_shutter" );
static const ter_str_id ter_t_reinforced_glass_shutter_open( "t_reinforced_glass_shutter_open" );
static const ter_str_id ter_t_sewage( "t_sewage" );
static const ter_str_id ter_t_sewage_pipe( "t_sewage_pipe" );
static const ter_str_id ter_t_sewage_pump( "t_sewage_pump" );
static const ter_str_id ter_t_thconc_floor( "t_thconc_floor" );
static const ter_str_id ter_t_vat( "t_vat" );
static const ter_str_id ter_t_wall_glass( "t_wall_glass" );
static const ter_str_id ter_t_wall_metal( "t_wall_metal" );
static const ter_str_id ter_t_water_pool( "t_water_pool" );

static const trap_str_id tr_portal( "tr_portal" );

computer_session::computer_session( computer &comp, ccb::sim::WorldRuntime *const world ) :
    comp( comp ), world_( world ), left( 1 ), top( 1 ), width( 78 ), height( 22 ) {}

computer_session::~computer_session() = default;

void computer_session::refresh()
{
    ccb::sim::session::render_terminal_screen( left, top, lines );
}

void computer_session::use()
{
    ccb::sim::prompts::run_computer_terminal_ui(
    [this]( const int term_width, const int term_height ) {
        width = term_width;
        height = term_height;
        use_loop();
    },
    [this]() {
        refresh();
    } );
}

void computer_session::use_loop()
{
    if( world_ == nullptr || world_->active_map_context() == nullptr ) {
        return;
    }
    map &here = world_->current_map();
    Character &player_character = here.world()->u();
    print_line( _( "Logging into %s…" ), comp.name );

    auto build_context = [&]() {
        ccb::domains::computer::computer_menu_context ctx;
        ctx.computer_name = comp.name;
        ctx.access_denied_msg = comp.access_denied;
        ctx.security = comp.security;
        ctx.attempt_blocked = calendar::now( here.world() ) < comp.next_attempt;
        ctx.has_failures = !comp.failures.empty();
        ctx.alerts = comp.alerts;
        ctx.options.reserve( comp.options.size() );
        ctx.option_securities.reserve( comp.options.size() );
        for( size_t i = 0; i < comp.options.size(); i++ ) {
            const bool activatable = can_activate( comp.options[i].action, here, player_character );
            std::string action_name = comp.options[i].name;
            if( !activatable ) {
                action_name = string_format( _( "%s (UNAVAILABLE)" ), action_name );
            }
            ctx.options.push_back( { static_cast<int>( i ), activatable, action_name } );
            ctx.option_securities.push_back( comp.options[i].security );
        }
        return ctx;
    };

    ccb::domains::computer::computer_menu_state fsm_state;
    ccb::domains::computer::computer_reply_choice reply =
        ccb::domains::computer::computer_reply_choice::none;
    int reply_index = -1;

    while( true ) {
        const ccb::domains::computer::computer_menu_context ctx = build_context();
        const ccb::domains::computer::computer_menu_step step =
            ccb::domains::computer::step_computer_menu( fsm_state, ctx, reply, reply_index );
        reply = ccb::domains::computer::computer_reply_choice::none;
        reply_index = -1;

        if( step.reset_terminal ) {
            reset_terminal();
        }
        switch( step.kind ) {
            case ccb::domains::computer::computer_step_kind::prompt_any:
                if( step.source_id == "computer_session::login_blocked" ) {
                    print_error( _( "Access is temporary blocked for security purposes." ) );
                    query_any( _( "Please contact the system administrator." ) );
                } else if( step.source_id == "computer_session::shutting_down" ) {
                    query_any( _( "Shutting down… press any key." ) );
                } else if( step.source_id == "computer_session::max_attempts" ) {
                    query_any( _( "Maximum login attempts exceeded.  Press any key…" ) );
                } else if( step.source_id == "computer_session::login_success" ) {
                    query_any( _( "Login successful.  Press any key…" ) );
                    reset_terminal();
                }
                break;

            case ccb::domains::computer::computer_step_kind::prompt_ynq:
                if( step.source_id == "computer_session::bypass_security" ) {
                    print_error( "%s", comp.access_denied );
                    switch( prompt_ynq( _( "Bypass security?" ) ) ) {
                        case ynq::quit:
                            reply = ccb::domains::computer::computer_reply_choice::quit;
                            break;
                        case ynq::no:
                            reply = ccb::domains::computer::computer_reply_choice::no;
                            break;
                        case ynq::yes:
                            reply = ccb::domains::computer::computer_reply_choice::yes;
                            break;
                    }
                } else if( step.source_id == "computer_session::hack_option" ) {
                    print_error( _( "Password required." ) );
                    reply = query_bool( _( "Hack into system?" ) )
                            ? ccb::domains::computer::computer_reply_choice::yes
                            : ccb::domains::computer::computer_reply_choice::no;
                }
                break;

            case ccb::domains::computer::computer_step_kind::attempt_hack_main:
                if( hack_attempt( player_character ) ) {
                    comp.security = 0;
                    reply = ccb::domains::computer::computer_reply_choice::hack_ok;
                } else {
                    reply = ccb::domains::computer::computer_reply_choice::hack_fail;
                }
                break;

            case ccb::domains::computer::computer_step_kind::attempt_hack_option:
                if( hack_attempt( player_character, step.option_security ) ) {
                    if( step.option_index >= 0 &&
                        static_cast<size_t>( step.option_index ) < comp.options.size() ) {
                        comp.options[step.option_index].security = 0;
                    }
                    reply = ccb::domains::computer::computer_reply_choice::hack_ok;
                } else {
                    reply = ccb::domains::computer::computer_reply_choice::hack_fail;
                }
                break;

            case ccb::domains::computer::computer_step_kind::choose_menu: {
                ++fsm_state.headless_iters;
                std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
                menu_opts.reserve( step.menu_options.size() );
                for( const auto &opt : step.menu_options ) {
                    menu_opts.emplace_back( opt.index, std::to_string( opt.index ),
                                            opt.label, opt.activatable );
                }
                ccb::sim::prompts::PromptMenuConfig cfg;
                cfg.text = string_format( _( "%s - Root Menu" ), comp.name );
                cfg.initial_selected = fsm_state.selected;
                const int menu_ret = ccb::sim::prompts::choose_gameplay_menu(
                                         "computer_session::use", cfg, menu_opts );
                if( menu_ret < 0 || static_cast<size_t>( menu_ret ) >= comp.options.size() ) {
                    reply = ccb::domains::computer::computer_reply_choice::cancel;
                } else {
                    reply = ccb::domains::computer::computer_reply_choice::select_index;
                    reply_index = menu_ret;
                }
                break;
            }

            case ccb::domains::computer::computer_step_kind::execute_action:
                if( step.option_index >= 0 &&
                    static_cast<size_t>( step.option_index ) < comp.options.size() ) {
                    const computer_action act = comp.options[step.option_index].action;
                    activate_function( act, here, player_character );
                }
                reset_terminal();
                break;

            case ccb::domains::computer::computer_step_kind::trigger_failure:
                activate_random_failure( here, player_character );
                reset_terminal();
                return;

            case ccb::domains::computer::computer_step_kind::exit_done:
                reset_terminal();
                return;
        }
    }
}

bool computer_session::hack_attempt( Character &you, int Security ) const
{
    if( Security == -1 ) {
        Security = comp.security;    // Set to main system security if no value passed
    }
    const int hack_skill = round( you.get_skill_level( skill_computer ) );

    // Every time you dig for lab notes, (or, in future, do other suspicious stuff?)
    // +2 dice to the system's hack-resistance
    // So practical max files from a given terminal = 5, at 10 Computer
    if( comp.alerts > 0 ) {
        Security += ( comp.alerts * 2 );
    }

    you.mod_moves( -( 10 * ( 5 + Security * 2 ) / std::max( 1, hack_skill + 1 ) ) );

    int player_roll = round( ccb::domains::character::get_greater_skill_or_knowledge_level( you, 
                                 skill_computer ) ); //this relates to the success of the roll for hacking - the practical skill covers the time.
    ///\EFFECT_INT <8 randomly penalizes hack attempts, 50% of the time
    if( you.get_int() < 8 && ccb::sim::random::chance( you.world(),  2 ) ) {
        player_roll -= ccb::sim::random::range( you.world(),  0, 8 - you.get_int() );
        ///\EFFECT_INT >8 randomly benefits hack attempts, 33% of the time
    } else if( you.get_int() > 8 && ccb::sim::random::chance( you.world(),  3 ) ) {
        player_roll += ccb::sim::random::range( you.world(),  0, you.get_int() - 8 );
    }

    ///\EFFECT_COMPUTER increases chance of successful hack attempt, vs Security level
    bool successful_attempt = dice( you.world(),  player_roll, 6 ) >= dice( you.world(),  Security, 6 );
    you.practice( skill_computer, successful_attempt ? ( 15 + Security * 3 ) : 7 );
    return successful_attempt;
}

static item *pick_estorage( units::ememory can_hold_ememory, Character &you )
{
    auto filter = [&can_hold_ememory]( const item & it ) {
        return ccb::domains::items::is_estorage( it ) && ccb::domains::items::remaining_ememory( it ) >= can_hold_ememory;
    };

    item_location loc;
    ccb::sim::prompts::inv_titled_filter_item_into( filter, you, _( "Choose device:" ), -1, {}, loc );
    if( loc ) {
        return &*loc;
    }
    return nullptr;
}

static void remove_submap_turrets( const map &here, const Character &you )
{
    ccb::sim::WorldRuntime *const wr = you.world() != nullptr ? you.world() : here.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    std::vector<monster *> to_remove;
    for( monster &critter : wr->creatures()->all_monsters() ) {
        // Check 1) same overmap coords, 2) turret, 3) hostile
        if( coords::project_to<coords::omt>( here.get_abs( critter.pos_bub() ) ) ==
            coords::project_to<coords::omt>( here.get_abs(
                    you.pos_bub() ) ) &&
            critter.has_flag( mon_flag_CONSOLE_DESPAWN ) &&
            critter.attitude_to( you ) == Creature::Attitude::HOSTILE ) {
            to_remove.push_back( &critter );
        }
    }
    for( monster *critter : to_remove ) {
        wr->creatures()->remove( *critter );
    }
}

const std::map<computer_action, void ( computer_session::* )( map &, Character & )>
computer_session::computer_action_functions = {
    { COMPACT_AMIGARA_LOG, &computer_session::action_amigara_log },
    { COMPACT_AMIGARA_START, &computer_session::action_amigara_start },
    { COMPACT_CASCADE, &computer_session::action_cascade },
    { COMPACT_COMPLETE_DISABLE_EXTERNAL_POWER, &computer_session::action_complete_disable_external_power },
    { COMPACT_CONVEYOR, &computer_session::action_conveyor },
    { COMPACT_DATA_ANAL, &computer_session::action_data_anal },
    { COMPACT_DEACTIVATE_SHOCK_VENT, &computer_session::action_deactivate_shock_vent },
    { COMPACT_DISCONNECT, &computer_session::action_disconnect },
    { COMPACT_DOWNLOAD_SOFTWARE, &computer_session::action_download_software },
    { COMPACT_ELEVATOR_ON, &computer_session::action_elevator_on },
    { COMPACT_EMERG_MESS, &computer_session::action_emerg_mess },
    { COMPACT_EMERG_REF_CENTER, &computer_session::action_emerg_ref_center },
    { COMPACT_EXTRACT_RAD_SOURCE, &computer_session::action_extract_rad_source },
    { COMPACT_GEIGER, &computer_session::action_geiger },
    { COMPACT_IRRADIATOR, &computer_session::action_irradiator },
    { COMPACT_LIST_BIONICS, &computer_session::action_list_bionics },
    { COMPACT_LIST_MUTATIONS, &computer_session::action_list_mutations },
    { COMPACT_LOCK, &computer_session::action_lock },
    { COMPACT_MAP_SEWER, &computer_session::action_map_sewer },
    { COMPACT_MAP_SUBWAY, &computer_session::action_map_subway },
    { COMPACT_MAPS, &computer_session::action_maps },
    { COMPACT_MISS_DISARM, &computer_session::action_miss_disarm },
    { COMPACT_MISS_LAUNCH, &computer_session::action_miss_launch },
    { COMPACT_OPEN, &computer_session::action_open },
    { COMPACT_OPEN_GATE, &computer_session::action_open_gate },
    { COMPACT_CLOSE_GATE, &computer_session::action_close_gate },
    { COMPACT_OPEN_DISARM, &computer_session::action_open_disarm },
    { COMPACT_PORTAL, &computer_session::action_portal },
    { COMPACT_RADIO_ARCHIVE, &computer_session::action_radio_archive },
    { COMPACT_RELEASE, &computer_session::action_release },
    { COMPACT_RELEASE_BIONICS, &computer_session::action_release_bionics },
    { COMPACT_RELEASE_DISARM, &computer_session::action_release_disarm },
    { COMPACT_REPEATER_MOD, &computer_session::action_repeater_mod },
    { COMPACT_RESEARCH, &computer_session::action_research },
    { COMPACT_SAMPLE, &computer_session::action_sample },
    { COMPACT_SHUTTERS, &computer_session::action_shutters },
    { COMPACT_SR1_MESS, &computer_session::action_sr1_mess },
    { COMPACT_SR2_MESS, &computer_session::action_sr2_mess },
    { COMPACT_SR3_MESS, &computer_session::action_sr3_mess },
    { COMPACT_SR4_MESS, &computer_session::action_sr4_mess },
    { COMPACT_SRCF_1_MESS, &computer_session::action_srcf_1_mess },
    { COMPACT_SRCF_2_MESS, &computer_session::action_srcf_2_mess },
    { COMPACT_SRCF_3_MESS, &computer_session::action_srcf_3_mess },
    { COMPACT_SRCF_ELEVATOR, &computer_session::action_srcf_elevator },
    { COMPACT_SRCF_SEAL, &computer_session::action_srcf_seal },
    { COMPACT_SRCF_SEAL_ORDER, &computer_session::action_srcf_seal_order },
    { COMPACT_TERMINATE, &computer_session::action_terminate },
    { COMPACT_TOLL, &computer_session::action_toll },
    { COMPACT_TOWER_UNRESPONSIVE, &computer_session::action_tower_unresponsive },
    { COMPACT_UNLOCK, &computer_session::action_unlock },
    { COMPACT_UNLOCK_DISARM, &computer_session::action_unlock_disarm },
};

//* Is the given position a specimen chamber eligible for termination */
static bool has_terminate_terrain( const map &here, const tripoint_bub_ms &p )
{
    const ter_id &t_north = here.ter( p + tripoint::north );
    const ter_id &t_south = here.ter( p + tripoint::south );
    return ( t_north == ter_t_reinforced_glass_lab &&
             t_south == ter_t_concrete_wall ) ||
           ( t_south == ter_t_reinforced_glass_lab &&
             t_north == ter_t_concrete_wall );
}

bool computer_session::can_activate( computer_action action, const map &here, const Character &you )
{
    switch( action ) {
        case COMPACT_LOCK:
            return ccb::domains::maps::has_nearby_ter( here,  you.pos_bub(), ter_t_door_metal_c, 8 );

        case COMPACT_RELEASE:
        case COMPACT_RELEASE_DISARM:
            return ccb::domains::maps::has_nearby_ter( here,  you.pos_bub(), ter_t_reinforced_glass_lab,
                                        25 );

        case COMPACT_RELEASE_BIONICS:
            return ccb::domains::maps::has_nearby_ter( here,  you.pos_bub(), ter_t_reinforced_glass_lab, 3 );

        case COMPACT_TERMINATE: {
            if( here.world() == nullptr || here.world()->creatures() == nullptr ) {
                return false;
            }
            creature_tracker &creatures = *here.world()->creatures();
            for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
                monster *const mon = creatures.creature_at<monster>( p );
                if( !mon ) {
                    continue;
                }
                if( has_terminate_terrain( here, p ) ) {
                    return true;
                }
            }
            return false;
        }

        case COMPACT_UNLOCK:
        case COMPACT_UNLOCK_DISARM:
            return ccb::domains::maps::has_nearby_ter( here,  you.pos_bub(), ter_t_door_metal_locked, 8 );

        default:
            return true;
    }
}

void computer_session::activate_function( computer_action action, map &here, Character &you )
{
    const auto it = computer_action_functions.find( action );
    if( it != computer_action_functions.end() ) {
        // Token move cost for any action, if an action takes longer decrement moves further.
        you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
        ( this->*( it->second ) )( here, you );
    }
}

void computer_session::action_open_disarm( map &here, Character &you )
{
    remove_submap_turrets( here, you );
    action_open( here, you );
}

void computer_session::action_open( map &here, Character &you )
{
    ccb::domains::maps::translate_radius( here,  ter_t_door_metal_locked, ter_t_floor, 25.0,
                           you.pos_bub(),
                           true );
    query_any( _( "Doors opened.  Press any key…" ) );
}

void computer_session::action_open_gate( map &here, Character &you )
{
    ccb::domains::maps::translate_radius( here,  ter_t_wall_metal, ter_t_metal_floor, 8.0,
                           you.pos_bub(),
                           true );
    query_any( _( "Gates opened.  Press any key…" ) );
}

void computer_session::action_close_gate( map &here, Character &you )
{
    ccb::domains::maps::translate_radius( here,  ter_t_metal_floor, ter_t_wall_metal, 8.0,
                           you.pos_bub(),
                           true );
    query_any( _( "Gates closed.  Press any key…" ) );
}

//LOCK AND UNLOCK are used to build more complex buildings
// that can have multiple doors that can be locked and be
// unlocked by different computers.
//Simply uses translate_radius which take a given radius and
// player position to determine which terrain tiles to edit.
void computer_session::action_lock( map &here, Character &you )
{
    ccb::domains::maps::translate_radius( here,  ter_t_door_metal_c, ter_t_door_metal_locked, 8.0,
                           you.pos_bub(),
                           true );
    query_any( _( "Lock enabled.  Press any key…" ) );
}

void computer_session::action_unlock_disarm( map &here, Character &you )
{
    remove_submap_turrets( here, you );
    action_unlock( here, you );
}

void computer_session::action_unlock( map &here, Character &you )
{
    ccb::domains::maps::translate_radius( here,  ter_t_door_metal_locked, ter_t_door_metal_c, 8.0,
                           you.pos_bub(),
                           true );
    query_any( _( "Lock disabled.  Press any key…" ) );
}

//Toll is required for the church/school computer/mechanism to function
void computer_session::action_toll( map & /*here*/, Character &you )
{
    if( calendar::now( you.world() ) < comp.next_attempt ) {
        print_error( _( "[Bellsystem 1.2] is currently in use." ) );
        query_any( _( "Please wait for at least one minute." ) );
        reset_terminal();
    } else {
        comp.next_attempt = calendar::now( you.world() ) + 1_minutes;
        sounds::sound( you.world(), you.pos_bub(), 120, sounds::sound_t::alarm,
                       //~ the sound of a church bell ringing
                       _( "Bohm…  Bohm…  Bohm…" ), true, "environment", "church_bells" );

        query_any( _( "[Bellsystem 1.2] activated.  Have a nice day." ) );
    }
}

void computer_session::action_sample( map &here, Character &you )
{
    you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        if( here.ter( p ) != ter_t_sewage_pump ) {
            continue;
        }
        for( const tripoint_bub_ms &n : here.points_in_radius( p, 1 ) ) {
            if( here.furn( n ) != furn_f_counter ) {
                continue;
            }
            bool found_item = false;
            item sewage( itype_sewage, calendar::now( here.world() ) );
            for( item &elem : here.i_at( n ) ) {
                int capa = ccb::domains::items::get_remaining_capacity_for_liquid( elem,  sewage );
                if( capa <= 0 ) {
                    continue;
                }
                sewage.charges = std::min( sewage.charges, capa );
                if( ccb::domains::items::can_contain( elem,  sewage ).success() ) {
                    elem.put_in( sewage, pocket_type::CONTAINER );
                }
                found_item = true;
                break;
            }
            if( !found_item ) {
                here.add_item_or_charges( n, sewage );
            }
        }
    }
}

void computer_session::helper_release( float radius, map &here, const Character &you )
{
    sounds::sound( you.world(), you.pos_bub(), 40, sounds::sound_t::alarm, _( "an alarm sound!" ),
                   false,
                   "environment",
                   "alarm" );
    ccb::domains::maps::translate_radius( here,  ter_t_reinforced_glass_lab, ter_t_thconc_floor, radius,
                           you.pos_bub(),
                           true );
    query_any( _( "Containment shields opened.  Press any key…" ) );
}


void computer_session::action_release( map &here, Character &you )
{
    if( you.world() != nullptr && you.world()->events() != nullptr ) {
        you.world()->events()->send<event_type::releases_subspace_specimens>();
    }
    helper_release( 25.0, here, you );
}

void computer_session::action_release_disarm( map &here, Character &you )
{
    remove_submap_turrets( here, you );
    action_release_bionics( here, you );
}

void computer_session::action_release_bionics( map &here, Character &you )
{
    helper_release( 3.0, here, you );
}

void computer_session::action_terminate( map &here, Character &you )
{
    const ccb::sim::WorldRuntime *const rt = here.world();
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return;
    }
    if( rt->events() != nullptr ) {
        rt->events()->send<event_type::terminates_subspace_specimens>();
    }
    creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        monster *const mon = creatures.creature_at<monster>( p );
        if( !mon ) {
            continue;
        }
        if( has_terminate_terrain( here, p ) ) {
            mon->die( &here, &you );
        }
    }
    query_any( _( "Subjects terminated.  Press any key…" ) );
}

void computer_session::action_portal( map &here, Character & /*you*/ )
{
    if( here.world() != nullptr && here.world()->events() != nullptr ) {
        here.world()->events()->send<event_type::opens_portal>();
    }
    for( const tripoint_bub_ms &tmp : here.points_on_zlevel() ) {
        int numtowers = 0;
        for( const tripoint_bub_ms &tmp2 : here.points_in_radius( tmp, 2 ) ) {
            if( here.ter( tmp2 ) == ter_t_radio_tower ) {
                numtowers++;
            }
        }
        if( numtowers >= 4 ) {
            if( here.tr_at( tmp ).id == tr_portal ) {
                here.remove_trap( tmp );
            } else {
                here.trap_set( tmp, tr_portal );
            }
        }
    }
}

void computer_session::action_cascade( map &here, Character &you )
{
    if( !query_bool( _( "WARNING: Resonance cascade carries severe risk!  Continue?" ) ) ) {
        return;
    }
    if( you.world() != nullptr && you.world()->events() != nullptr ) {
        you.world()->events()->send<event_type::causes_resonance_cascade>();
    }
    tripoint_bub_ms player_pos = you.pos_bub();
    std::vector<tripoint_bub_ms> cascade_points;
    for( const tripoint_bub_ms &dest : here.points_in_radius( player_pos, 10 ) ) {
        if( here.ter( dest ) == ter_t_radio_tower ) {
            cascade_points.push_back( dest );
        }
    }
    if( ccb::sim::WorldRuntime *const wr = you.world() != nullptr ? you.world() : world_ ) {
        explosion_handler::resonance_cascade(
            *wr, random_entry( wr, cascade_points, player_pos ) );
    }
}

void computer_session::action_research( map &here, Character &you )
{
    // TODO: seed should probably be a member of the computer, or better: of the computer action.
    // It is here to ensure one computer reporting the same text on each invocation.
    const int seed = std::hash<tripoint_abs_sm> {}( here.get_abs_sub() ) + comp.alerts;
    std::optional<translation> log = SNIPPET.random_from_category( "lab_notes", seed );
    if( !log.has_value() ) {
        log = to_translation( "No data found." );
    } else {
        you.mod_moves( -to_moves<int>( 1_seconds ) * 0.7 );
    }

    print_text( "%s", log.value() );
    // One's an anomaly
    if( comp.alerts == 0 ) {
        query_any( _( "Local data-access error logged, alerting helpdesk.  Press any key…" ) );
        comp.alerts ++;
    } else {
        // Two's a trend.
        query_any(
            _( "Warning: anomalous archive-access activity detected at this node.  Press any key…" ) );
        comp.alerts ++;
    }
}

void computer_session::action_radio_archive( map & /*here*/, Character &you )
{
    you.mod_moves( -to_moves<int>( 3_seconds ) );
    sfx::fade_audio_channel( sfx::channel::radio, 100 );
    sfx::play_ambient_variant_sound( you.world(), "radio", "inaudible_chatter", 100,
                                     sfx::channel::radio, 2000 );
    print_text( "Accessing archive.  Playing audio recording nr %d.\n%s",
                ccb::sim::random::range( you.world(),  1, 9999 ),
                SNIPPET.random_from_category( "radio_archive", you.world() ).value_or( translation() ) );
    if( ccb::sim::random::chance( you.world(),  3 ) ) {
        query_any( _( "Warning: restricted data access.  Attempt logged.  Press any key…" ) );
        comp.alerts ++;
    } else {
        query_any( _( "Press any key…" ) );
    }
    sfx::fade_audio_channel( sfx::channel::radio, 100 );
}

void computer_session::action_maps( map & /*here*/, Character &you )
{
    you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
    const tripoint_abs_omt center = you.pos_abs_omt();
    if( you.world() != nullptr && you.world()->overmaps() != nullptr ) {
        you.world()->overmaps()->reveal( center.xy(), 40, 0 );
    }
    query_any(
        _( "Surface map data downloaded.  Local anomalous-access error logged.  Press any key…" ) );
    comp.remove_option( COMPACT_MAPS );
    comp.alerts ++;
}

void computer_session::helper_map( bool ( *func )( const oter_id & ), const char *query,
                                   enum computer_action action, Character &you )
{
    you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
    const tripoint_abs_omt center = you.pos_abs_omt();
    std::unordered_set<tripoint_abs_omt> visited;
    if( you.world() != nullptr && you.world()->overmaps() != nullptr ) {
        overmapbuffer &omb = *you.world()->overmaps();
        const auto pred = [&center, &func, &omb]( const tripoint_abs_omt & p ) {
            const oter_id &oter = omb.ter( p );
            return square_dist( center, p ) <= 90 && func( oter );
        };
        for( const auto p : ff::point_flood_fill_4_connected<std::vector>( center, visited, pred ) ) {
            omb.set_seen( p, om_vision_level::details );
        }
    }
    query_any( query );
    comp.remove_option( action );
}

void computer_session::action_map_sewer( map & /*here*/, Character &you )
{
    helper_map(
    []( const oter_id & oter ) {
        return ( oter->get_type_id() == oter_type_sewer ) ||
               is_ot_match( "sewage", oter, ot_match_type::prefix );
    },
    _( "Sewage map data downloaded.  Press any key…" ), COMPACT_MAP_SEWER, you );
}

void computer_session::action_map_subway( map & /*here*/, Character &you )
{
    helper_map(
    []( const oter_id & oter ) {
        return oter->get_type_id() == oter_type_subway;
    },
    _( "Subway map data downloaded.  Press any key…" ), COMPACT_MAP_SUBWAY, you );
}

void computer_session::action_miss_disarm( map &here, Character &you )
{
    // TODO: stop the nuke from creating radioactive clouds.
    const std::string prompt_msg = _( "Disarm missile." );
    if( ccb::sim::prompts::confirm_gameplay_yn(
            "computer_session::action_miss_disarm", prompt_msg ) ) {
        if( you.world() != nullptr && you.world()->events() != nullptr ) {
            you.world()->events()->send<event_type::disarms_nuke>();
        }
        ccb::sim::messages::push( you.world(),  m_info, _( "Nuclear missile disarmed!" ) );
        //disable missile.
        comp.options.clear();
        activate_failure( COMPFAIL_SHUTDOWN, here, you );
    } else {
        ccb::sim::messages::push( you.world(),  m_neutral, _( "Nuclear missile remains active." ) );
        return;
    }
}

void computer_session::action_miss_launch( map &here, Character &you )
{
    // Target Acquisition.
    const std::optional<ccb::protocol::world_coord> target_opt =
        ccb::sim::prompts::prompt_gameplay_omt_point(
            _( "Choose a target for the nuclear missile." ), 0 );
    if( !target_opt ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "Target acquisition canceled." ) );
        return;
    }

    const std::string confirm_msg = _( "Confirm nuclear missile launch." );
    if( ccb::sim::prompts::confirm_gameplay_yn(
            "computer_session::action_miss_launch", confirm_msg ) ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "Nuclear missile launched!" ) );
        //Remove the option to fire another missile.
        comp.options.clear();
    } else {
        ccb::sim::messages::push( you.world(),  m_info, _( "Nuclear missile launch aborted." ) );
        return;
    }

    //Put some smoke gas and explosions at the nuke location.
    const tripoint_bub_ms nuke_location = { you.pos_bub() - point( 12, 0 ) };
    for( const tripoint_bub_ms &loc : here.points_in_radius( nuke_location, 5, 0 ) ) {
        if( ccb::sim::random::chance( you.world(),  4 ) ) {
            here.add_field( loc, fd_smoke, ccb::sim::random::range( you.world(),  1, 9 ) );
        }
    }

    //Only explode once. But make it large.
    explosion_handler::explosion( &you, &here, nuke_location, 2000, 0.7, true );

    //...ERASE MISSILE, OPEN SILO, DISABLE COMPUTER
    // For each level between here and the surface, remove the missile
    for( int level = here.get_abs_sub().z(); level <= 0; level++ ) {
        map tmpmap;
        tmpmap.bind_world( here.world() );
        tmpmap.load( tripoint_abs_sm( here.get_abs_sub().xy(), level ),
                     false );

        if( level < 0 ) {
            ccb::domains::maps::translate( tmpmap,  ter_t_missile, ter_t_open_air );
        } else {
            ccb::domains::maps::translate( tmpmap,  ter_t_metal_floor, ter_t_open_air );
        }
        tmpmap.save();
    }

    if( here.world() != nullptr && here.world()->overmaps() != nullptr ) {
        here.world()->overmaps()->place_special( *overmap_special_Crater,
                tripoint_abs_omt( target_opt->x, target_opt->y, target_opt->z ),
                om_direction::type::north, false, true );
    }

    activate_failure( COMPFAIL_SHUTDOWN, here, you );
}

void computer_session::action_list_bionics( map &here, Character &you )
{
    you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
    std::vector<std::string> names;
    int more = 0;
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        for( item &elem : here.i_at( p ) ) {
            if( ccb::domains::items::is_bionic( elem ) ) {
                if( static_cast<int>( names.size() ) < TERMY - 8 ) {
                    names.push_back( elem.type_name() );
                } else {
                    more++;
                }
            }
        }
    }

    reset_terminal();

    print_newline();
    print_line( _( "Bionic access - Manifest:" ) );
    print_newline();

    for( auto &name : names ) {
        print_line( "%s", name );
    }
    if( more > 0 ) {
        print_line( n_gettext( "%d OTHER FOUND…", "%d OTHERS FOUND…", more ), more );
    }

    print_newline();
    query_any( _( "Press any key…" ) );
}

void computer_session::action_list_mutations( map & /*here*/, Character & /*you*/ )
{
    std::vector<std::pair<std::string, mutation_category_id>> mutation_categories_list;
    mutation_categories_list.reserve( mutations_category.size() );
    for( const std::pair<const mutation_category_id, std::vector<trait_id> > &mut_cat :
         mutations_category ) {
        mutation_categories_list.emplace_back( mut_cat.first.c_str(), mut_cat.first );
    }
    const std::string ss_title = _( "Choose mutation category" );
    std::sort( mutation_categories_list.begin(), mutation_categories_list.end(), localized_compare );
    std::vector<ccb::sim::prompts::PromptMenuOption> ss_options;
    ss_options.reserve( mutation_categories_list.size() );
    int menu_ind = 0;
    for( const std::pair<std::string, mutation_category_id> &mut_cat : mutation_categories_list ) {
        ss_options.emplace_back( menu_ind, std::to_string( menu_ind ), mut_cat.first, true );
        ++menu_ind;
    }
    ccb::sim::prompts::PromptMenuConfig ss_cfg;
    ss_cfg.text = ss_title;
    const int ss_ret = ccb::sim::prompts::choose_gameplay_menu(
                           "computer_session::action_list_mutations_cat", ss_cfg, ss_options );

    if( ss_ret >= 0 && ss_ret < static_cast< int >( mutation_categories_list.size() ) ) {
        const mutation_category_trait &category = mutation_category_trait::get_category(
                mutation_categories_list[ss_ret].second );
        const std::vector<trait_id> category_mutations = mutations_category[category.id];

        auto display_mutation_info = [&]( const int idx ) {
            const mutation_branch &mdata = category_mutations[idx].obj();
            reset_terminal();
            print_text( _( "Description: %s" ), colorize( mdata.desc(), c_white ) );

            if( !mdata.replacements.empty() ) {
                print_indented_line( 1, width - 2, _( "Changes to:" ) );
                for( const trait_id &replacement : mdata.replacements ) {
                    print_indented_line( 1, width - 2, _( "%s" ), colorize( replacement->name(), c_white ) );
                }
                print_newline();
            }

            if( !mdata.cancels.empty() ) {
                print_indented_line( 1, width - 2, _( "Cancels:" ) );
                for( const trait_id &cancel : mdata.cancels ) {
                    print_indented_line( 1, width - 2, _( "%s" ), colorize( cancel->name(), c_white ) );
                }
            }
        };

        std::vector<ccb::sim::prompts::PromptMenuOption> item_options;
        item_options.reserve( category_mutations.size() );
        for( size_t i = 0; i < category_mutations.size(); ++i ) {
            const std::string name = category_mutations[i].obj().name();
            item_options.emplace_back(
                static_cast<int>( i ), std::to_string( i ), name, true, -2 );
        }
        for( int iters = 0; iters < 256; ++iters ) {
            ccb::sim::prompts::PromptMenuConfig item_cfg;
            item_cfg.text = category.id.str();
            const int chosen = ccb::sim::prompts::choose_gameplay_menu(
                                   "computer_session::action_list_mutations_item",
                                   item_cfg, item_options );
            if( chosen < 0 || static_cast<size_t>( chosen ) >= category_mutations.size() ) {
                break;
            }
            display_mutation_info( chosen );
        }
    }
}

void computer_session::action_elevator_on( map &here, Character & /*you*/ )
{
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        if( here.ter( p ) == ter_t_elevator_control_off ) {
            here.ter_set( p, ter_t_elevator_control );
        }
    }
    query_any( _( "Elevator activated.  Press any key…" ) );
}

void computer_session::action_amigara_log( map &here, Character &you )
{
    if( here.world() != nullptr && here.world()->timed_events() != nullptr ) {
        here.world()->timed_events()->add(
            timed_event_type::AMIGARA_WHISPERS, calendar::now( here.world() ) + 5_minutes );
    }

    tripoint_abs_sm abs_loc = here.get_abs_sub();
    point_abs_sm abs_sub = abs_loc.xy();

    constexpr std::array amigara_categories = { "amigara1", "amigara2", "amigara3" };
    for( const std::string category : amigara_categories ) {
        you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
        reset_terminal();
        print_line( _( "NEPower Mine%s Log" ), abs_sub.to_string() );
        print_text( "%s", SNIPPET.random_from_category( category, you.world() ).value_or( translation() ) );

        if( !query_bool( _( "Continue reading?" ) ) ) {
            return;
        }
    }
    reset_terminal();
    for( int i = 0; i < 10; i++ ) {
        print_gibberish_line();
    }
    print_newline();
    print_newline();
    print_newline();
    print_line( _( "AMIGARA PROJECT" ) );
    print_newline();
    print_newline();
    if( !query_bool( _( "Continue reading?" ) ) ) {
        return;
    }
    you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
    reset_terminal();
    print_line( _( "SITE %d%d%d\n"
                   "PERTINENT FOREMAN LOGS WILL BE PREPENDED TO NOTES" ),
                abs_loc.x(), abs_loc.y(), std::abs( abs_loc.z() ) );
    print_text( "%s", SNIPPET.random_from_category( "amigara4",
                you.world() ).value_or( translation() ) );
    print_gibberish_line();
    print_gibberish_line();
    print_newline();
    print_error( _( "FILE CORRUPTED, PRESS ANY KEY…" ) );
    query_any();
    reset_terminal();
}

void computer_session::action_amigara_start( map &here, Character & /*you*/ )
{
    if( here.world() != nullptr && here.world()->timed_events() != nullptr ) {
        here.world()->timed_events()->add(
            timed_event_type::AMIGARA, calendar::now( here.world() ) + 10_seconds );
    }
    // Disable this action to prevent further amigara events, which would lead to
    // further amigara monster, which would lead to further artifacts.
    comp.remove_option( COMPACT_AMIGARA_START );
}

void computer_session::action_complete_disable_external_power( map & /*here*/, Character &you )
{
    for( mission *miss : you.get_active_missions() ) {
        static const mission_type_id commo_2 = mission_MISSION_OLD_GUARD_NEC_COMMO_2;
        if( miss->mission_id() == commo_2 ) {
            print_error( _( "--ACCESS GRANTED--" ) );
            print_error( _( "Mission Complete!" ) );
            miss->step_complete( 1 );
            query_any();
            return;
        }
    }
    print_error( _( "ACCESS DENIED" ) );
    query_any();
}

void computer_session::action_repeater_mod( map &here, Character &you )
{
    static const mission_type_id commo_3 = mission_MISSION_OLD_GUARD_NEC_COMMO_3;
    static const mission_type_id commo_4 = mission_MISSION_OLD_GUARD_NEC_COMMO_4;
    static const mission_type_id repeat = mission_MISSION_OLD_GUARD_REPEATER;
    static const mission_type_id repeatb = mission_MISSION_OLD_GUARD_REPEATER_BEGIN;
    if( you.has_amount( itype_radio_repeater_mod, 1 ) ) {
        if( !( ccb::domains::character::has_mission_id( you,  commo_3 ) || ccb::domains::character::has_mission_id( you,  commo_4 ) ||
               ccb::domains::character::has_mission_id( you,  repeat ) || ccb::domains::character::has_mission_id( you,  repeatb ) ) ) {
            print_error( _( "You wouldn't gain anything from installing this repeater.  "
                            "However, someone else in the wasteland might reward you "
                            "for doing so." ) );
            query_any();
        }
        for( mission *miss : you.get_active_missions() ) {
            const mission_type_id id = miss->mission_id();
            if( id == commo_3 || id == commo_4 || id == repeat || id == repeatb ) {
                miss->step_complete( 1 );
                print_line( _( "Repeater mod installed…" ) );
                print_line( _( "Mission Complete!" ) );
                you.use_amount( itype_radio_repeater_mod, 1 );
                query_any();
                comp.options.clear();
                activate_failure( COMPFAIL_SHUTDOWN, here, you );
                break;
            }
        }

    } else {
        print_error( _( "You do not have a repeater mod to install…" ) );
        query_any();
    }
}

void computer_session::action_download_software( map & /*here*/, Character &you )
{
    mission *miss = ( you.world() != nullptr && you.world()->missions() != nullptr ) ?
                    you.world()->missions()->find( comp.mission_id ) : nullptr;
    if( miss == nullptr ) {
        debugmsg( _( "Computer couldn't find its mission!" ) );
        return;
    }
    item software( miss->get_item_id(), calendar::turn_zero );
    units::ememory downloaded_size = ccb::domains::items::ememory_size( software );

    if( item *const estorage = pick_estorage( downloaded_size, you ) ) {
        you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
        software.mission_id = comp.mission_id;
        estorage->put_in( software, pocket_type::E_FILE_STORAGE );
        print_line( string_format( _( "%s downloaded." ), software.tname() ) );
    } else {
        print_error( string_format( _( "Electronic storage device with %s free required!" ),
                                    units::display( downloaded_size ) ) );
    }
    query_any();
}

void computer_session::action_data_anal( map &here, Character &you )
{
    you.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );
    for( const tripoint_bub_ms &dest : here.points_in_radius( you.pos_bub(), 2 ) ) {
        if( here.ter( dest ) == ter_t_floor_blue ) {
            print_error( _( "PROCESSING DATA" ) );
            map_stack items = here.i_at( dest );
            if( items.empty() ) {
                print_error( _( "ERROR: Please place memory bank in scan area." ) );
            } else if( items.size() > 1 ) {
                print_error( _( "ERROR: Please only scan one item at a time." ) );
            } else if( items.only_item().typeId() != itype_usb_drive &&
                       items.only_item().typeId() != itype_black_box ) {
                print_error( _( "ERROR: Memory bank destroyed or not present." ) );
            } else if( items.only_item().typeId() == itype_usb_drive &&
                       items.only_item().empty() ) {
                print_error( _( "ERROR: Memory bank is empty." ) );
            } else { // Success!
                if( items.only_item().typeId() == itype_black_box ) {
                    print_line( _( "Memory Bank: Military Hexron Encryption\nPrinting Transcript\n" ) );
                    item transcript( itype_black_box_transcript, calendar::now( here.world() ) );
                    here.add_item_or_charges( you.pos_bub(), transcript );
                } else {
                    print_line( _( "Memory Bank: Unencrypted\nNothing of interest.\n" ) );
                }
            }
        }
    }
    query_any( _( "Press any key…" ) );
}

void computer_session::action_disconnect( map & /*here*/, Character & /*you*/ )
{
    reset_terminal();
    print_line( _( "\n"
                   "ERROR: NETWORK DISCONNECT\n"
                   "UNABLE TO REACH NETWORK ROUTER OR PROXY.  PLEASE CONTACT YOUR\n"
                   "SYSTEM ADMINISTRATOR TO RESOLVE THIS ISSUE.\n"
                   "  \n" ) );
    query_any( _( "Press any key to continue…" ) );
}

void computer_session::action_emerg_mess( map & /*here*/, Character & /*you*/ )
{
    print_line( _( "GREETINGS CITIZEN.  A BIOLOGICAL ATTACK HAS TAKEN PLACE AND A STATE OF\n"
                   "EMERGENCY HAS BEEN DECLARED.  EMERGENCY PERSONNEL WILL BE AIDING YOU\n"
                   "SHORTLY.  TO ENSURE YOUR SAFETY PLEASE FOLLOW THE STEPS BELOW.\n"
                   "\n"
                   "1. DO NOT PANIC.\n"
                   "2. REMAIN INSIDE THE BUILDING.\n"
                   "3. SEEK SHELTER IN THE BASEMENT.\n"
                   "4. USE PROVIDED GAS MASKS.\n"
                   "5. AWAIT FURTHER INSTRUCTIONS.\n"
                   "\n"
                   "  \n" ) );
    query_any( _( "Press any key to continue…" ) );
}

void computer_session::action_tower_unresponsive( map & /*here*/, Character & /*you*/ )
{
    print_line( _( "  WARNING, RADIO TOWER IS UNRESPONSIVE.\n"
                   "  \n"
                   "  BACKUP POWER INSUFFICIENT TO MEET BROADCASTING REQUIREMENTS.\n"
                   "  IN THE EVENT OF AN EMERGENCY, CONTACT LOCAL NATIONAL GUARD\n"
                   "  UNITS TO RECEIVE PRIORITY WHEN GENERATORS ARE BEING DEPLOYED.\n"
                   "  \n"
                   "  \n" ) );
    query_any( _( "Press any key to continue…" ) );
}

void computer_session::action_sr1_mess( map & /*here*/, Character & /*you*/ )
{
    reset_terminal();
    print_text( "%s", SNIPPET.random_from_category( "sr1_mess" ).value_or( translation() ) );
    query_any( _( "Press any key to continue…" ) );
}

void computer_session::action_sr2_mess( map & /*here*/, Character & /*you*/ )
{
    reset_terminal();
    print_text( "%s", SNIPPET.random_from_category( "sr2_mess" ).value_or( translation() ) );
    query_any( _( "Press any key to continue…" ) );
}

void computer_session::action_sr3_mess( map & /*here*/, Character & /*you*/ )
{
    reset_terminal();
    print_text( "%s", SNIPPET.random_from_category( "sr3_mess" ).value_or( translation() ) );
    query_any( _( "Press any key to continue…" ) );
}

void computer_session::action_sr4_mess( map & /*here*/, Character & /*you*/ )
{
    reset_terminal();
    print_text( "%s", SNIPPET.random_from_category( "sr4_mess" ).value_or( translation() ) );
    query_any( _( "Press any key to continue…" ) );
}

void computer_session::action_srcf_1_mess( map & /*here*/, Character & /*you*/ )
{
    reset_terminal();
    print_text( "%s", SNIPPET.random_from_category( "scrf_1_mess" ).value_or( translation() ) );
    query_any( _( "Press any key to continue…" ) );
}

void computer_session::action_srcf_2_mess( map & /*here*/, Character & /*you*/ )
{
    reset_terminal();
    print_text( "%s", SNIPPET.random_from_category( "scrf_2_1_mess" ).value_or( translation() ) );
    query_any( _( "Press any key to continue…" ) );
    reset_terminal();
    print_text( "%s", SNIPPET.random_from_category( "scrf_2_2_mess" ).value_or( translation() ) );
    query_any( _( "Press any key to continue…" ) );
}

void computer_session::action_srcf_3_mess( map & /*here*/, Character & /*you*/ )
{
    reset_terminal();
    print_text( "%s", SNIPPET.random_from_category( "scrf_3_mess" ).value_or( translation() ) );
    query_any( _( "Press any key to continue…" ) );
}

void computer_session::action_srcf_seal_order( map & /*here*/, Character & /*you*/ )
{
    reset_terminal();
    print_text( "%s", SNIPPET.random_from_category( "scrf_seal_order" ).value_or( translation() ) );
    query_any( _( "Press any key to continue…" ) );
}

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

void computer_session::action_emerg_ref_center( map & /*here*/, Character &you )
{
    reset_terminal();
    print_line( _( "SEARCHING FOR NEAREST REFUGEE CENTER, PLEASE WAIT…" ) );

    tripoint_abs_omt mission_target;
    // Check completed missions too, so people can't repeatedly get the mission.
    const std::vector<mission *> completed_missions = you.get_completed_missions();
    std::vector<mission *> missions = you.get_active_missions();
    missions.insert( missions.end(), completed_missions.begin(), completed_missions.end() );

    auto is_refugee_mission = [ &mission_target ]( mission * mission ) {
        if( mission->get_type().id == mission_MISSION_REACH_REFUGEE_CENTER ) {
            mission_target = mission->get_target();
            return true;
        }

        return false;
    };

    const bool has_mission = std::any_of( missions.begin(), missions.end(), is_refugee_mission );

    if( !has_mission && you.world() != nullptr && you.world()->missions() != nullptr ) {
        mission *new_mission =
            you.world()->missions()->reserve_new(
                mission_MISSION_REACH_REFUGEE_CENTER, character_id() );
        new_mission->assign( you );
        mission_target = new_mission->get_target();
    }

    //~555-0164 is a fake phone number in the US, please replace it with a number that will not cause issues in your locale if possible.
    print_line( _( "\nREFUGEE CENTER FOUND!  LOCATION: %d %s\n\n"
                   "IF YOU HAVE ANY FEEDBACK CONCERNING YOUR VISIT PLEASE CONTACT\n"
                   "THE DEPARTMENT OF EMERGENCY MANAGEMENT PUBLIC AFFAIRS OFFICE.\n"
                   "THE LOCAL OFFICE CAN BE REACHED BETWEEN THE HOURS OF 9AM AND\n"
                   "4PM AT 555-0164.\n"
                   "\n"
                   "IF YOU WOULD LIKE TO SPEAK WITH SOMEONE IN PERSON OR WOULD LIKE\n"
                   "TO WRITE US A LETTER PLEASE SEND IT TO…\n" ),
                rl_dist( you.pos_abs_omt(), mission_target ),
                direction_name_short(
                    direction_from( you.pos_abs_omt(), mission_target ) ) );

    query_any( _( "Press any key to continue…" ) );
    reset_terminal();
}

template<typename ...Args>
bool computer_session::query_bool( const std::string &text, Args &&... args )
{
    return prompt_ynq( text, std::forward<Args>( args )... ) == ynq::yes;
}

template<typename ...Args>
bool computer_session::query_any( const std::string &text, Args &&... args )
{
    const std::string msg = string_format( text, std::forward<Args>( args )... );
    print_indented_line( 0, width, "%s", msg );
    return ccb::sim::prompts::wait_terminal_any_key(
    "computer_session::query_any", msg, []() {
        ccb::sim::prompts::redraw_gameplay_ui();
    } );
}

bool computer_session::query_any()
{
    return ccb::sim::prompts::wait_terminal_any_key(
    "computer_session::query_any", "", []() {
        ccb::sim::prompts::redraw_gameplay_ui();
    } );
}

template<typename ...Args>
computer_session::ynq computer_session::prompt_ynq( const std::string &text, Args &&... args )
{
    const std::string formatted_text = string_format( text, std::forward<Args>( args )... );
    const int res = ccb::sim::prompts::prompt_terminal_ynq(
                        "computer_session::prompt_ynq", formatted_text,
    [this]( const std::string & line ) {
        print_indented_line( 0, width, "%s", line );
    },
    []() {
        ccb::sim::prompts::redraw_gameplay_ui();
    } );
    if( res == 0 ) {
        return ynq::yes;
    }
    if( res == 1 ) {
        return ynq::no;
    }
    return ynq::quit;
}

template<typename ...Args>
void computer_session::print_indented_line( const int indent, const int text_width,
        const std::string &text, Args &&... args )
{
    if( text_width <= 0 || height <= 0 ) {
        return;
    }
    const size_t uheight = static_cast<size_t>( height );
    const std::string formatted_text = string_format( text, std::forward<Args>( args )... );
    std::vector<std::string> folded = foldstring( formatted_text, text_width );
    if( folded.size() >= uheight ) {
        lines.clear();
    } else if( lines.size() + folded.size() > uheight ) {
        lines.erase( lines.begin(), lines.begin() + ( lines.size() + folded.size() - uheight ) );
    }
    lines.reserve( uheight );
    for( auto it = folded.size() >= uheight ? folded.end() - uheight : folded.begin();
         it < folded.end(); ++it ) {
        lines.emplace_back( indent, *it );
    }
}

template<typename ...Args>
void computer_session::print_line( const std::string &text, Args &&... args )
{
    print_indented_line( 0, width, text, std::forward<Args>( args )... );
}

template<typename ...Args>
void computer_session::print_error( const std::string &text, Args &&... args )
{
    const std::string formatted_text = string_format( text, std::forward<Args>( args )... );
    print_indented_line( 0, width, "%s", colorize( formatted_text, c_red ) );
}

template<typename ...Args>
void computer_session::print_text( const std::string &text, Args &&... args )
{
    print_indented_line( 1, width - 2, text, std::forward<Args>( args )... );
    print_newline();
}

void computer_session::print_gibberish_line()
{
    std::string gibberish;
    int length = rng_visual( 50, 70 );
    for( int i = 0; i < length; i++ ) {
        switch( rng_visual( 0, 4 ) ) {
            case 0:
                gibberish += static_cast<char>( '0' + rng_visual( 0, 9 ) );
                break;
            case 1:
            case 2:
                gibberish += static_cast<char>( 'a' + rng_visual( 0, 25 ) );
                break;
            case 3:
            case 4:
                gibberish += static_cast<char>( 'A' + rng_visual( 0, 25 ) );
                break;
        }
    }
    print_indented_line( 0, width, "%s", colorize( gibberish, c_yellow ) );
}

void computer_session::reset_terminal()
{
    lines.clear();
}

void computer_session::print_newline()
{
    if( height <= 0 ) {
        return;
    }
    const size_t uheight = static_cast<size_t>( height );
    if( lines.size() >= uheight ) {
        lines.erase( lines.begin(), lines.end() - ( uheight - 1 ) );
    }
    lines.emplace_back();
}
