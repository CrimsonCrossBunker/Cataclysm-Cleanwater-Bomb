#include "legacy_frontends/menus/veh_interact.h"
#include "legacy_frontends/menus/veh_interact_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/pimpl.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/creatures/creature_tracker.h"
#include "item.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/itype.h"
#include "domains/items/visitable.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_work_types.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "session/multiplayer/mp_client_conn.h"

namespace
{
const itype_id fuel_type_battery( "battery" );
const quality_id qual_HOSE( "HOSE" );
const quality_id qual_JACK( "JACK" );
const quality_id qual_LIFT( "LIFT" );
const skill_id skill_mechanics( "mechanics" );
const trait_id trait_BADBACK( "BADBACK" );
const trait_id trait_DEBUG_HS( "DEBUG_HS" );
const trait_id trait_STRONGBACK( "STRONGBACK" );

bool has_any_siphonable_liquid( const vehicle &veh )
{
    for( const vpart_reference &vp : veh.get_any_parts( VPFLAG_FLUIDTANK ) ) {
        if( vp.part().base.has_item_with( []( const item & it ) {
        return it.made_of( phase_id::LIQUID );
        } ) ) {
            return true;
        }
    }
    return false;
}

bool has_any_solid_fuel( const vehicle &veh )
{
    for( const auto &e : veh.fuels_left() ) {
        if( e.first != fuel_type_battery && item::find_type( e.first )->phase == phase_id::SOLID ) {
            return true;
        }
    }
    return false;
}

void build_install_tab_filters( std::vector<vpart_category> &tab_list,
                                std::vector<std::function<bool( const vpart_info * )>> &tab_filters,
                                const std::string &filter )
{
    tab_list.clear();
    for( const vpart_category &cat : vpart_category::all() ) {
        tab_list.push_back( cat );
        if( cat.get_id() == "_all" ) {
            tab_filters.emplace_back( []( const vpart_info * ) {
                return true;
            } );
        } else if( cat.get_id() == "_filter" ) {
            tab_filters.emplace_back( [&filter]( const vpart_info * p ) {
                return lcmatch( p->name(), filter );
            } );
        } else {
            tab_filters.emplace_back( [ cat = cat.get_id()]( const vpart_info * p ) {
                return p->has_category( cat );
            } );
        }
    }
}
} // namespace

void veh_interact::cache_tool_availability()
{
    cached_most_repairable.reset();
    map &here = get_map();

    Character &player_character = get_player_character();
    crafting_inv = &player_character.crafting_inventory();
    install_requirements_available = installation_requirement_availability( player_character,
                                     *crafting_inv );
    install_candidates_by_name.clear();
    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        if( !vpi.has_flag( "NO_INSTALL_HIDDEN" ) && !vpi.has_flag( VPFLAG_APPLIANCE ) ) {
            install_candidates_by_name.push_back( &vpi );
        }
    }
    std::sort( install_candidates_by_name.begin(), install_candidates_by_name.end(),
    []( const vpart_info * a, const vpart_info * b ) {
        return localized_compare( a->name(), b->name() );
    } );

    cache_tool_availability_update_lifting( player_character.pos_bub() );
    max_jack = lifting_quality_to_mass( available_vehicle_jack_quality( player_character, here,
                                        *veh ) );
}

void veh_interact::cache_tool_availability_update_lifting( const tripoint_bub_ms &world_cursor_pos )
{
    max_lift = ccb::domains::character::best_nearby_lifting_assist( get_player_character(),
               world_cursor_pos );
}

bool veh_interact::cant_do_target_check( const map &here, vehicle_action mode, bool &enough_morale,
        bool &enough_light, bool &has_tools, bool &part_free ) const
{
    const vehicle_part_range vpr = veh->get_all_parts();
    avatar &player_character = get_avatar();
    switch( mode ) {
        case VEHICLE_INSTALL:
            enough_morale = ccb::domains::character::has_morale_to_craft( player_character );
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            has_tools = true;
            return !can_mount.empty();
        case VEHICLE_REPAIR:
            enough_morale = ccb::domains::character::has_morale_to_craft( player_character );
            has_tools = true;
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            return !need_repair.empty() && cpart >= 0;
        case VEHICLE_MEND_FAULTS: {
            enough_morale = ccb::domains::character::has_morale_to_craft( player_character );
            const bool toggling = player_character.has_trait( trait_DEBUG_HS );
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            has_tools = true;
            return std::any_of( vpr.begin(), vpr.end(), [toggling]( const vpart_reference & pt ) {
                return pt.part().is_available() &&
                       !( toggling ? pt.part().faults_potential().empty() : pt.part().faults().empty() );
            } );
        }
        case VEHICLE_REFILL:
            has_tools = true;
            return std::any_of( vpr.begin(), vpr.end(), [this, &here]( const vpart_reference & pt ) {
                return ccb::legacy_frontends::menus::veh_interact_detail::can_refill_part( here, pt.part() ) &&
                       !veh->is_part_locked_or_covered( static_cast<int>( pt.part_index() ) );
            } );
        case VEHICLE_REMOVE:
            enough_morale = ccb::domains::character::has_morale_to_craft( player_character );
            part_free = parts_here.size() > 1 ||
                        ( cpart >= 0 && ccb::domains::vehicles::topology::can_unmount(
                              *( veh ), veh->part( cpart ) ).success() );
            has_tools = true;
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            return cpart >= 0;
        case VEHICLE_SIPHON:
            has_tools = player_character.crafting_inventory( false ).has_quality( qual_HOSE );
            return has_any_siphonable_liquid( *veh );
        case VEHICLE_UNLOAD:
            has_tools = true;
            return has_any_solid_fuel( *veh );
        case VEHICLE_SHAPE:
        case VEHICLE_RELABEL:
            has_tools = true;
            return cpart >= 0;
        default:
            return false;
    }
}

task_reason veh_interact::cant_do( const map &here, vehicle_action mode )
{
    bool enough_morale = true;
    bool has_tools = false;
    bool part_free = true;
    bool enough_light = true;
    avatar &player_character = get_avatar();
    if( mode == VEHICLE_ASSIGN_CREW ) {
        if( g->allies().empty() ) {
            return task_reason::INVALID_TARGET;
        }
        const vehicle_part_range vpr = veh->get_all_parts();
        return std::any_of( vpr.begin(), vpr.end(), []( const vpart_reference & e ) {
            return e.part().is_seat();
        } ) ? task_reason::CAN_DO : task_reason::INVALID_TARGET;
    }
    if( mode != VEHICLE_INSTALL && mode != VEHICLE_REPAIR && mode != VEHICLE_MEND_FAULTS &&
        mode != VEHICLE_REFILL && mode != VEHICLE_REMOVE && mode != VEHICLE_SIPHON &&
        mode != VEHICLE_UNLOAD && mode != VEHICLE_SHAPE && mode != VEHICLE_RELABEL ) {
        return task_reason::UNKNOWN_TASK;
    }
    const bool valid_target = cant_do_target_check(
                                  here, mode, enough_morale, enough_light, has_tools, part_free );
    if( std::abs( veh->velocity ) > 100 || player_character.body_state().controlling_vehicle ) {
        return task_reason::MOVING_VEHICLE;
    }
    if( !valid_target ) {
        return task_reason::INVALID_TARGET;
    }
    if( !enough_morale ) {
        return task_reason::LOW_MORALE;
    }
    if( !enough_light ) {
        return task_reason::LOW_LIGHT;
    }
    if( !has_tools ) {
        return task_reason::LACK_TOOLS;
    }
    if( !part_free ) {
        return task_reason::NOT_FREE;
    }
    return task_reason::CAN_DO;
}

bool veh_interact::can_self_jack( map &here )
{
    return has_vehicle_self_jack( *veh, vehicle_jack_quality( here, *veh ) );
}

bool veh_interact::update_service_part_requirements( map &here )
{
    std::string nmsg =
        _( "The mechanic supplies all skills, tools, lifting, and installation materials.\n" );
    if( service_area_end ) {
        const int total = vehicle_service_installation_area_size(
                              *service_area_start, *service_area_end );
        const int eligible = static_cast<int>( service_installation_mounts(
                here, *veh, *service_area_start, *service_area_end, *sel_vpart_info,
                cursor_level ).size() );
        nmsg += string_format( _( "Install one identical part at each of %1$d eligible tiles.\n"
                                  "%2$d tiles in the selected rectangle cannot accept this part.\n" ),
                               eligible, total - eligible );
        nmsg += ccb::domains::vehicles::drivetrain::format_driveline_install_hint(
                    *veh, *sel_vpart_info, -cursor_vp_mount );
        sel_vpart_info->format_description( nmsg, c_light_gray, getmaxx( w_msg ) - 4 );
        msg = colorize( nmsg, c_light_gray );
        return eligible > 0;
    }
    const std::optional<std::string> denial = service_installation_denial(
                *veh, -cursor_vp_mount, *sel_vpart_info, cursor_level );
    if( denial ) {
        nmsg += _( "<color_white>Cannot install due to:</color>\n> " );
        nmsg += colorize( *denial, c_red ) + "\n";
    }
    nmsg += ccb::domains::vehicles::drivetrain::format_driveline_install_hint(
                *veh, *sel_vpart_info, -cursor_vp_mount );
    sel_vpart_info->format_description( nmsg, c_light_gray, getmaxx( w_msg ) - 4 );
    msg = colorize( nmsg, c_light_gray );
    return !denial;
}

bool veh_interact::check_install_preconditions( std::string &deny_msg ) const
{
    if( std::any_of( parts_here.begin(), parts_here.end(), [&]( const int e ) {
    return veh->part( e ).has_flag( vp_flag::carried_flag );
    } ) ) {
        deny_msg = _( "Unracking is required before installing any parts here." );
        return false;
    }
    if( const std::optional<std::string> conflict =
            ccb::domains::vehicles::fuel::has_engine_conflict( *( veh ), *sel_vpart_info ) ) {
        //~ %1$s is fuel_type
        deny_msg = string_format( _( "Only one %1$s powered engine can be installed." ), conflict.value() );
        return false;
    }
    if( veh->has_part( "NO_MODIFY_VEHICLE" ) && !sel_vpart_info->has_flag( "SIMPLE_PART" ) ) {
        deny_msg = _( "This vehicle cannot be modified in this way.\n" );
        return false;
    }
    if( sel_vpart_info->has_flag( "NO_INSTALL_PLAYER" ) ) {
        deny_msg = _( "This part cannot be installed.\n" );
        return false;
    }
    if( sel_vpart_info->has_flag( "FUNNEL" ) &&
    std::none_of( parts_here.begin(), parts_here.end(), [&]( const int e ) {
    return veh->part( e ).is_tank();
    } ) ) {
        deny_msg = _( "Funnels need to be installed over a tank." );
        return false;
    }
    if( sel_vpart_info->has_flag( "TURRET" ) &&
    std::any_of( parts_here.begin(), parts_here.end(), [&]( const int e ) {
    return veh->part( e ).is_turret();
    } ) ) {
        deny_msg = _( "Can't install turret on another turret." );
        return false;
    }
    return true;
}

bool veh_interact::update_part_requirements( map &here )
{
    if( sel_vpart_info == nullptr ) {
        return false;
    }
    if( vehicle_service_mode ) {
        return update_service_part_requirements( here );
    }
    std::string deny_msg;
    if( !check_install_preconditions( deny_msg ) ) {
        msg = deny_msg;
        return false;
    }

    const auto extra = additional_vehicle_installation_skills(
                           *veh, -cursor_vp_mount, *sel_vpart_info );
    const int engines = extra.engines;
    const int dif_eng = extra.engine_skill;
    const int dif_steering = extra.steering_skill;

    const requirement_data reqs = sel_vpart_info->install_requirements();
    avatar &player_character = get_avatar();
    std::string nmsg;
    bool ok = format_reqs( nmsg, reqs, sel_vpart_info->install_skills,
                           sel_vpart_info->install_time( player_character ), true );

    nmsg += _( "<color_white>Additional requirements:</color>\n" );

    const bool allow_more_eng = engines < 2 || player_character.has_trait( trait_DEBUG_HS );
    if( dif_eng > 0 ) {
        if( !allow_more_eng || player_character.get_knowledge_level( skill_mechanics ) < dif_eng ) {
            ok = false;
        }
        if( allow_more_eng ) {
            nmsg += string_format( _( "> %1$s%2$s %3$i</color> for extra engines." ),
                                   ccb::legacy_frontends::menus::veh_interact_detail::status_color(
                                       player_character.get_knowledge_level( skill_mechanics ) >= dif_eng ),
                                   skill_mechanics.obj().name(), dif_eng ) + "\n";
        } else {
            nmsg += _( "> <color_red>You cannot install any more engines on this vehicle.</color>" ) +
                    std::string( "\n" );
        }
    }
    if( dif_steering > 0 ) {
        if( player_character.get_knowledge_level( skill_mechanics ) < dif_steering ) {
            ok = false;
        }
        nmsg += string_format( _( "> %1$s%2$s %3$i</color> for extra steering axles." ),
                               ccb::legacy_frontends::menus::veh_interact_detail::status_color(
                                   player_character.get_knowledge_level( skill_mechanics ) >= dif_steering ),
                               skill_mechanics.obj().name(), dif_steering ) + "\n";
    }

    std::pair<bool, std::string> res = calc_lift_requirements( here, *sel_vpart_info );
    if( !res.first ) {
        ok = res.first;
    }
    nmsg += res.second;

    const ret_val<void> can_mount = ccb::domains::vehicles::topology::can_mount(
                                        *( veh ), tripoint_rel_ms( -cursor_vp_mount, cursor_level ),
                                        *sel_vpart_info );
    if( !can_mount.success() ) {
        ok = false;
        nmsg += _( "<color_white>Cannot install due to:</color>\n> " ) +
                colorize( can_mount.str(), c_red ) + "\n";
    }

    nmsg += ccb::domains::vehicles::drivetrain::format_driveline_install_hint(
                *veh, *sel_vpart_info, -cursor_vp_mount );
    sel_vpart_info->format_description( nmsg, c_light_gray, getmaxx( w_msg ) - 4 );
    msg = colorize( nmsg, c_light_gray );
    return can_mount.success() && ( ok || player_character.has_trait( trait_DEBUG_HS ) );
}

void veh_interact::move_fuel_cursor( map &here, int delta )
{
    int max_fuel_indicators = static_cast<int>(
                                  ccb::domains::vehicles::fuel::get_printable_fuel_types( *( veh ), here ).size() );
    int height = 5;
    fuel_index += delta;

    if( fuel_index < 0 ) {
        fuel_index = 0;
    } else if( fuel_index > max_fuel_indicators - height ) {
        fuel_index = std::max( max_fuel_indicators - height, 0 );
    }
}

bool veh_interact::confirm_install_selection( map &here, task_reason reason, bool can_install )
{
    ( void )here;
    if( !can_install || sel_vpart_info == nullptr ) {
        return false;
    }
    switch( reason ) {
        case task_reason::LOW_MORALE:
            msg = _( "Your morale is too low to construct…" );
            return true;
        case task_reason::LOW_LIGHT:
            msg = _( "It's too dark to see what you are doing…" );
            return true;
        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't install parts while driving." );
            return true;
        default:
            break;
    }
    avatar &player_character = get_avatar();
    if( !vehicle_service_mode &&
        ccb::domains::vehicles::kinematics::would_install_prevent_flyable(
            *( veh ), *sel_vpart_info, player_character ) ) {
        if( !query_yn( _( "Installing this part will mean that this vehicle is no longer "
                          "flightworthy.  Continue?" ) ) ) {
            return true;
        }
        flight_loss_confirmed = true;
        if( !cata_mp::is_client_mode() ) {
            ccb::domains::vehicles::kinematics::set_flyable( *( veh ), false );
        }
    }
    if( ccb::domains::vehicles::topology::is_foldable( *( veh ) ) &&
        !sel_vpart_info->folded_volume ) {
        if( !query_yn( _( "Installing this part will make the vehicle unfoldable.  Continue?" ) ) ) {
            return true;
        }
        fold_loss_confirmed = true;
    }

    sel_cmd = VEHICLE_INSTALL;
    return true;
}

void veh_interact::do_install( map &here )
{
    flight_loss_confirmed = false;
    fold_loss_confirmed = false;
    const task_reason reason = vehicle_service_mode ?
                               ( can_mount.empty() ? task_reason::INVALID_TARGET : task_reason::CAN_DO ) :
                               cant_do( here, VEHICLE_INSTALL );

    if( reason == task_reason::INVALID_TARGET ) {
        msg = service_area_end ? _( "No available part can be installed in the selected rectangle." ) :
              _( "Cannot install any part here." );
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = service_area_end ? _( "Choose one part type to install throughout the selected area:" ) :
            _( "Choose new part to install here:" );

    restore_on_out_of_scope prev_install_info( std::move( install_info ) );
    install_info = std::make_unique<install_info_t>();

    std::string filter;
    std::vector<vpart_category> &tab_list = install_info->tab_list;
    std::vector<std::function<bool( const vpart_info * )>> tab_filters;
    build_install_tab_filters( tab_list, tab_filters, filter );

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );
    int &pos = install_info->pos = 0;
    size_t &tab = install_info->tab = 0;
    std::vector<const vpart_info *> &tab_vparts = install_info->tab_vparts;

    while( true ) {
        tab = ( tab + tab_list.size() ) % tab_list.size();
        tab_vparts.clear();
        std::copy_if( can_mount.begin(), can_mount.end(), std::back_inserter( tab_vparts ),
                      tab_filters[tab] );
        sel_vpart_info = pos >= 0 && pos < static_cast<int>( tab_vparts.size() )
                         ? tab_vparts[pos] : nullptr;

        const bool can_install = update_part_requirements( here );
        ui_manager::redraw();

        const std::string action = main_context.handle_input();
        msg.reset();
        if( action == "FILTER" ) {
            string_input_popup_imgui popup( 34 );
            popup.set_text( _( "Search for part" ) );
            popup.set_description( _( "Filter" ) );
            popup.set_max_input_length( 100 );
            filter = popup.query();
            tab = tab_filters.size() - 1;
            pos = 0;
        } else if( action == "REPAIR" ) {
            filter.clear();
            tab = 0;
            pos = 0;
        } else if( action == "INSTALL" || action == "CONFIRM" ) {
            if( confirm_install_selection( here, reason, can_install ) ) {
                return;
            }
        } else if( action == "QUIT" ) {
            sel_vpart_info = nullptr;
            return;
        } else if( action == "PREV_TAB" ) {
            pos = 0;
            tab--;
        } else if( action == "NEXT_TAB" ) {
            pos = 0;
            tab++;
        } else if( action == "DESC_LIST_DOWN" ) {
            w_msg_scroll_offset++;
        } else if( action == "DESC_LIST_UP" ) {
            w_msg_scroll_offset--;
        } else {
            move_in_list( pos, action, tab_vparts.size(), 2 );
            pos = std::max( pos, 0 );
        }
    }
}

bool veh_interact::move_in_list( int &pos, const std::string &action, const int size,
                                 const int header ) const
{
    int lines_per_page = page_size - header;
    if( action == "PREV_TAB" || action == "LEFT" || action == "PAGE_UP" ) {
        pos -= lines_per_page;
    } else if( action == "NEXT_TAB" || action == "RIGHT" || action == "PAGE_DOWN" ) {
        pos += lines_per_page;
    } else if( action == "UP" ) {
        pos--;
    } else if( action == "DOWN" ) {
        pos++;
    } else {
        return false;
    }
    if( pos < 0 ) {
        pos = size - 1;
    } else if( pos >= size ) {
        pos = 0;
    }
    return true;
}

std::pair<bool, std::string> veh_interact::calc_lift_requirements( map &here,
        const vpart_info &sel_vpart_info )
{
    int lvl = 0;
    int str = 0;
    quality_id qual;
    bool use_aid = false;
    bool use_str = false;
    bool ok = true;
    std::string nmsg;
    avatar &player_character = get_avatar();

    if( sel_vpart_info.has_flag( "NEEDS_JACKING" ) ) {
        if( terrain_here.has_flag( ter_furn_flag::TFLAG_LIQUID ) ) {
            const auto wrap_badter = foldstring(
                                         _( "<color_red>Unsuitable terrain</color> for working on part that requires jacking." ),
                                         getmaxx( w_msg ) - 4 );
            nmsg += "> " + wrap_badter[0] + "\n";
            for( size_t i = 1; i < wrap_badter.size(); i++ ) {
                nmsg += "  " + wrap_badter[i] + "\n";
            }
            return std::pair<bool, std::string>( false, nmsg );
        }
        qual = qual_JACK;
        lvl = vehicle_jack_quality( here, *veh );
        str = ccb::domains::vehicles::kinematics::lift_strength( *( veh ), here );
        use_aid = ( max_jack >= lifting_quality_to_mass( lvl ) ) || can_self_jack( here );
        use_str = ccb::domains::character::can_lift( player_character, *veh, here );
    } else {
        item base( sel_vpart_info.base_item );
        qual = qual_LIFT;
        lvl = std::ceil( units::quantity<double, units::mass::unit_type>( base.weight() ) /
                         lifting_quality_to_mass( 1 ) );
        str = ccb::domains::items::lift_strength( base );
        use_aid = max_lift >= base.weight();
        use_str = ccb::domains::character::can_lift( player_character, base );
    }

    if( !( use_aid || use_str ) ) {
        ok = false;
    }

    std::string str_suffix;
    int lift_strength = ccb::domains::character::get_lift_str( player_character );
    int total_lift_strength = lift_strength + ccb::domains::character::get_lift_assist(
                                  player_character );
    int total_base_strength = ccb::domains::character::get_arm_str( player_character ) +
                              ccb::domains::character::get_lift_assist( player_character );

    if( player_character.has_trait( trait_STRONGBACK ) && total_lift_strength >= str &&
        total_base_strength < str ) {
        str_suffix = string_format( _( "(Strong Back helped, giving +%d strength)" ),
                                    lift_strength - player_character.get_str() );
    } else if( player_character.has_trait( trait_BADBACK ) && total_base_strength >= str &&
               total_lift_strength < str ) {
        str_suffix = string_format( _( "(Bad Back reduced usable strength by %d)" ),
                                    lift_strength - player_character.get_str() );
    }
    if( player_character.get_str() > lift_strength ) {
        str_suffix += str_suffix.empty() ? "" : "  ";
        str_suffix += string_format( _( "(Effective lifting strength is %d)" ), lift_strength );
    }

    nc_color aid_color = use_aid ? c_green : ( use_str ? c_dark_gray : c_red );
    nc_color str_color = use_str ? c_green : ( use_aid ? c_dark_gray : c_red );
    const std::vector<Character *> helpers = ccb::domains::character::get_crafting_helpers(
                player_character );
    std::string aid_string = string_format( _( "1 tool with %1$s %2$d" ),
                                            qual.obj().name, lvl );
    std::string str_string = !helpers.empty()
                             ? string_format( _( "strength ( assisted ) %d %s" ), str, str_suffix )
                             : string_format( _( "strength %d %s" ), str, str_suffix );

    nmsg += string_format( _( "> %1$s <color_white>OR</color> %2$s" ),
                           colorize( aid_string, aid_color ),
                           colorize( str_string, str_color ) ) + "\n";

    return std::pair<bool, std::string>( ok, nmsg );
}

std::map<const vpart_info *, bool> veh_interact::installation_requirement_availability(
    const Character &actor, const temp_crafting_inventory &inv )
{
    std::map<const vpart_info *, bool> result;
    std::set<itype_id> component_types;
    inv.visit_items( [&component_types]( item * it, item * ) {
        if( veh_utils::is_installable_component( *it ) ) {
            component_types.insert( it->typeId() );
        }
        return VisitResponse::NEXT;
    } );
    const bool hammerspace = actor.has_trait( trait_DEBUG_HS );
    scoped_provider_quality_cache qualities( inv );
    for( const vpart_info &vpart : vehicles::parts::get_all() ) {
        const requirement_data requirements = vpart.install_requirements();
        const bool possible = hammerspace || std::all_of(
                                  requirements.get_components().begin(), requirements.get_components().end(),
        [&component_types]( const std::vector<item_comp> &alternatives ) {
            return std::any_of( alternatives.begin(), alternatives.end(),
            [&component_types]( const item_comp & component ) {
                return component.count == 0 || component_types.count( component.type ) != 0;
            } );
        } );
        result.emplace( &vpart, possible && requirements.can_make_with_inventory(
                            &actor, inv, veh_utils::is_installable_component, 1,
                            craft_flags::none, false ) );
    }
    return result;
}

bool veh_interact::can_potentially_install( const vpart_info &vpart )
{
    if( vehicle_service_mode ) {
        return service_install_items != nullptr &&
               service_install_items->count( vpart.base_item ) > 0 &&
               !vpart.has_flag( VPFLAG_APPLIANCE );
    }
    bool engine_reqs_met = true;
    const auto available = install_requirements_available.find( &vpart );
    const bool can_make = available != install_requirements_available.end() && available->second;
    bool hammerspace = get_player_character().has_trait( trait_DEBUG_HS );

    int engines = 0;
    if( vpart.has_flag( VPFLAG_ENGINE ) && vpart.has_flag( "E_HIGHER_SKILL" ) ) {
        for( const vpart_reference &vp : veh->get_avail_parts( "ENGINE" ) ) {
            if( vp.has_feature( "E_HIGHER_SKILL" ) ) {
                engines++;
            }
        }
        engine_reqs_met = engines < 2;
    }

    return hammerspace || ( can_make && engine_reqs_met && !vpart.has_flag( VPFLAG_APPLIANCE ) );
}
