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

static const furn_str_id furn_f_counter( "f_counter" );
static const itype_id itype_sewage( "sewage" );
static const mission_type_id mission_MISSION_REACH_REFUGEE_CENTER( "MISSION_REACH_REFUGEE_CENTER" );
static const skill_id skill_computer( "computer" );
static const ter_str_id ter_t_concrete_wall( "t_concrete_wall" );
static const ter_str_id ter_t_door_metal_c( "t_door_metal_c" );
static const ter_str_id ter_t_door_metal_locked( "t_door_metal_locked" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_metal_floor( "t_metal_floor" );
static const ter_str_id ter_t_radio_tower( "t_radio_tower" );
static const ter_str_id ter_t_reinforced_glass_lab( "t_reinforced_glass_lab" );
static const ter_str_id ter_t_sewage_pump( "t_sewage_pump" );
static const ter_str_id ter_t_thconc_floor( "t_thconc_floor" );
static const ter_str_id ter_t_wall_metal( "t_wall_metal" );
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

bool computer_session::query_any()
{
    return ccb::sim::prompts::wait_terminal_any_key(
    "computer_session::query_any", "", []() {
        ccb::sim::prompts::redraw_gameplay_ui();
    } );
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
