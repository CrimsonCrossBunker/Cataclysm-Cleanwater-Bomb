#include "domains/computer/computer_session.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"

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

static const itype_id itype_black_box( "black_box" );
static const itype_id itype_black_box_transcript( "black_box_transcript" );
static const itype_id itype_radio_repeater_mod( "radio_repeater_mod" );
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
static const oter_type_str_id oter_type_sewer( "sewer" );
static const oter_type_str_id oter_type_subway( "subway" );
static const overmap_special_id overmap_special_Crater( "Crater" );
static const ter_str_id ter_t_elevator_control( "t_elevator_control" );
static const ter_str_id ter_t_elevator_control_off( "t_elevator_control_off" );
static const ter_str_id ter_t_floor_blue( "t_floor_blue" );
static const ter_str_id ter_t_metal_floor( "t_metal_floor" );
static const ter_str_id ter_t_missile( "t_missile" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_radio_tower( "t_radio_tower" );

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
                if( static_cast<int>( names.size() ) < ccb::sim::session::terminal_height() - 8 ) {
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
