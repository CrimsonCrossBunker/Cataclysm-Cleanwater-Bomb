#include "legacy_frontends/menus/veh_interact.h"
#include "legacy_frontends/menus/veh_interact_internal.h"

#include <cstddef>
#include <cstdint>
#include <functional>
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
#include "domains/character/character_id.h"
#include "domains/character/pimpl.h"
#include "domains/crafting/requirements.h"
#include "domains/items/handle_liquid.h"
#include "item.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color.h"
#include "domains/systems/enums.h"
#include "domains/systems/messages.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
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
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "session/multiplayer/mp_client_conn.h"

namespace
{
const itype_id fuel_type_battery( "battery" );
const itype_id itype_plut_cell( "plut_cell" );
const proficiency_id proficiency_prof_aircraft_mechanic( "prof_aircraft_mechanic" );
const trait_id trait_DEBUG_HS( "DEBUG_HS" );

bool check_repair_reason_msg( task_reason reason, std::optional<std::string> &msg )
{
    switch( reason ) {
        case task_reason::LOW_MORALE:
            msg = _( "Your morale is too low to repair…" );
            return false;
        case task_reason::LOW_LIGHT:
            msg = _( "It's too dark to see what you are doing…" );
            return false;
        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't repair stuff while driving." );
            return false;
        case task_reason::INVALID_TARGET:
            msg = _( "There are no parts which can be repaired on this vehicle." );
            return false;
        default:
            return true;
    }
}
} // namespace

bool veh_interact::build_repair_message( map &here, vehicle_part &pt,
        const Character &player_character, std::string &nmsg, bool &would_prevent_flying )
{
    const vpart_info &vp = pt.info();
    bool ok = true;
    if( veh->is_part_locked_or_covered( veh->index_of_part( &pt ), &player_character ) ) {
        nmsg += colorize(
                    _( "You must open or unlock the door, hood, or trunk covering this part before repairing it.\n" ),
                    c_light_red );
        ok = false;
    } else if( pt.is_broken() ) {
        ok = format_reqs( nmsg, vp.install_requirements(), vp.install_skills,
                          vp.install_time( player_character ), true );
        if( pt.info().has_flag( "NEEDS_JACKING" ) ) {
            nmsg += _( "<color_white>Additional requirements:</color>\n" );
            std::pair<bool, std::string> res = calc_lift_requirements( here, pt.info() );
            if( !res.first ) {
                ok = false;
            }
            nmsg += res.second;
        }
        if( pt.has_flag( vp_flag::carried_flag ) ) {
            nmsg += colorize( _( "\nUnracking is required before replacing this part.\n" ),
                              c_red );
            ok = false;
        }
    } else if( !pt.is_repairable() ) {
        nmsg += colorize( _( "This part cannot be repaired.\n" ), c_light_red );
        ok = false;
    } else if( veh->has_part( "NO_MODIFY_VEHICLE" ) && !vp.has_flag( "SIMPLE_PART" ) ) {
        nmsg += colorize( _( "This vehicle cannot be repaired.\n" ), c_light_red );
        ok = false;
    } else {
        const int levels = ccb::domains::items::repairable_levels( pt.base );
        ok = format_reqs( nmsg, vp.repair_requirements() * levels, vp.repair_skills,
                          vp.repair_time( player_character ) * levels );
    }

    would_prevent_flying = ccb::domains::vehicles::kinematics::would_repair_prevent_flyable(
                               *( veh ), pt, player_character );
    if( would_prevent_flying &&
        !player_character.has_proficiency( proficiency_prof_aircraft_mechanic ) ) {
        nmsg += string_format(
                    _( "\n<color_yellow>You require the \"%s\" proficiency to repair this part safely!</color>\n\n" ),
                    proficiency_prof_aircraft_mechanic->name() );
    }
    const nc_color desc_color = pt.is_broken() ? c_dark_gray : c_light_gray;
    vp.format_description( nmsg, desc_color, getmaxx( w_msg ) - 4 );
    return ok;
}

bool veh_interact::try_start_repair( map &here, vehicle_part &pt, bool ok,
                                     bool would_prevent_flying, task_reason &reason )
{
    avatar &player_character = get_avatar();
    if( would_prevent_flying ) {
        if( query_yn(
                _( "Repairing this part will mean that this vehicle is no longer flightworthy.  Continue?" ) ) ) {
            flight_loss_confirmed = true;
            if( !cata_mp::is_client_mode() ) {
                ccb::domains::vehicles::kinematics::set_flyable( *( veh ), false );
            }
        } else {
            ok = false;
        }
    }
    if( !ok ) {
        return false;
    }
    reason = cant_do( here, VEHICLE_REPAIR );
    if( !check_repair_reason_msg( reason, msg ) ) {
        return true;
    }
    sel_vehicle_part = &pt;
    sel_vpart_info = &pt.info();
    for( const Character *helper : ccb::domains::character::get_crafting_helpers( player_character ) ) {
        add_msg( m_info, _( "%s helps with this task…" ), helper->get_name() );
    }
    sel_cmd = VEHICLE_REPAIR;
    return true;
}

void veh_interact::do_repair( map &here )
{
    flight_loss_confirmed = false;
    task_reason reason = cant_do( here, VEHICLE_REPAIR );

    if( reason == task_reason::INVALID_TARGET ) {
        vehicle_part *most_repairable = get_most_repairable_part();
        if( most_repairable && most_repairable->is_repairable() ) {
            cursor_level = most_repairable->mount_level;
            move_cursor( here, ( most_repairable->mount.raw() + cursor_vp_mount ).rotate( 3 ) );
            return;
        }
    }
    if( !check_repair_reason_msg( reason, msg ) ) {
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Choose a part here to repair:" );
    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );
    int pos = 0;
    restore_on_out_of_scope prev_hilight_part( highlight_part );
    avatar &player_character = get_avatar();

    while( true ) {
        vehicle_part &pt = veh->part( parts_here[need_repair[pos]] );
        std::string nmsg;
        bool would_prevent_flying = false;
        const bool ok = build_repair_message( here, pt, player_character, nmsg, would_prevent_flying );
        msg = colorize( nmsg, c_light_gray );
        highlight_part = need_repair[pos];
        ui_manager::redraw();

        const std::string action = main_context.handle_input();
        msg.reset();
        if( ( action == "REPAIR" || action == "CONFIRM" ) && ok ) {
            if( try_start_repair( here, pt, ok, would_prevent_flying, reason ) ) {
                return;
            }
        } else if( action == "QUIT" ) {
            return;
        } else {
            move_in_list( pos, action, need_repair.size() );
        }
    }
}

void veh_interact::do_mend( map &here )
{
    switch( cant_do( here, VEHICLE_MEND_FAULTS ) ) {
        case task_reason::LOW_MORALE:
            msg = _( "Your morale is too low to mend…" );
            return;
        case task_reason::LOW_LIGHT:
            msg = _( "It's too dark to see what you are doing…" );
            return;
        case task_reason::INVALID_TARGET:
            msg = _( "No faulty parts require mending." );
            return;
        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't mend stuff while driving." );
            return;
        default:
            break;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Choose a part here to mend:" );

    avatar &player_character = get_avatar();
    const bool toggling = player_character.has_trait( trait_DEBUG_HS );
    auto sel = [this, toggling]( const map &, const vehicle_part & pt ) {
        if( veh->is_part_locked_or_covered( veh->index_of_part( &pt ) ) ) {
            return false;
        }
        return toggling ? !pt.faults_potential().empty() : !pt.faults().empty();
    };

    auto act = [&]( const map &, const vehicle_part & pt ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            ccb::domains::character::mend_item(
                player_character, veh->part_base( veh->index_of_part( &pt ) ) );
        } );
        sel_cmd = VEHICLE_QUIT;
    };

    overview( here, sel, act );
}

void veh_interact::do_refill( map &here )
{
    switch( cant_do( here, VEHICLE_REFILL ) ) {
        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't refill a moving vehicle." );
            return;
        case task_reason::INVALID_TARGET:
            msg = _( "No parts can currently be refilled." );
            return;
        default:
            break;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Select part to refill:" );

    auto act = [&]( const map &, const vehicle_part & pt ) {
        const auto validate = [&]( const item & source ) {
            return can_refill_vehicle_part( pt, source );
        };
        refill_target = g->inv_map_splice( validate, string_format( _( "Refill %s" ), pt.name() ), 1 );
        if( refill_target ) {
            sel_vehicle_part = &pt;
            sel_vpart_info = &pt.info();
            sel_cmd = VEHICLE_REFILL;
        }
    };

    auto refill_pred = [this]( const map & here_map, const vehicle_part & pt ) {
        return ccb::legacy_frontends::menus::veh_interact_detail::can_refill_part( here_map, pt ) &&
               !veh->is_part_locked_or_covered( veh->index_of_part( &pt ) );
    };

    overview( here, refill_pred, act );
}

bool veh_interact::can_remove_part( map &here, int idx, const Character &you )
{
    sel_vehicle_part = &veh->part( idx );
    sel_vpart_info = &sel_vehicle_part->info();
    std::string nmsg;
    bool smash_remove = sel_vpart_info->has_flag( "SMASH_REMOVE" );

    if( const auto denial = vehicle_part_removal_denial( *veh, *sel_vehicle_part ) ) {
        msg = *denial;
        return false;
    }

    if( sel_vehicle_part->is_broken() ) {
        nmsg += string_format(
                    _( "<color_white>Removing the broken %1$s may yield some fragments.</color>\n" ),
                    sel_vehicle_part->name() );
    } else if( smash_remove ) {
        std::set<std::string> removed_names;
        for( const item &it : sel_vehicle_part->pieces_for_broken_part( calendar::turn ) ) {
            removed_names.insert( it.tname() );
        }
        nmsg += string_format( _( "<color_white>Removing the %1$s may yield:</color>\n> %2$s\n" ),
                               sel_vehicle_part->name(), enumerate_as_string( removed_names ) );
    } else {
        item result_of_removal = ccb::domains::vehicles::topology::part_to_item(
                                     *( veh ), here, *sel_vehicle_part );
        nmsg += string_format(
                    _( "<color_white>Removing the %1$s will yield:</color>\n> %2$s\n" ),
                    sel_vehicle_part->name(), result_of_removal.display_name() );

        std::map<itype_id, int> unique_salvageable_items;
        for( const item &it : sel_vehicle_part->get_salvageable( calendar::turn ) ) {
            unique_salvageable_items[ it.typeId() ] += it.count();
        }
        for( const auto &entry : unique_salvageable_items ) {
            const item salvage( entry.first );
            nmsg += "> " + ccb::domains::items::display_name_with_count( salvage, entry.second ) + "\n";
        }
    }

    const requirement_data reqs = sel_vpart_info->removal_requirements();
    bool ok = format_reqs( nmsg, reqs, sel_vpart_info->removal_skills,
                           sel_vpart_info->removal_time( you ) );

    nmsg += _( "<color_white>Additional requirements:</color>\n" );

    std::pair<bool, std::string> res = calc_lift_requirements( here, *sel_vpart_info );
    if( !res.first ) {
        ok = res.first;
    }
    nmsg += res.second;

    const ret_val<void> unmount = ccb::domains::vehicles::topology::can_unmount(
                                      *( veh ), *sel_vehicle_part );
    if( !unmount.success() ) {
        nmsg += string_format( _( "> %1$s%2$s</color>" ),
                               ccb::legacy_frontends::menus::veh_interact_detail::status_color( false ),
                               unmount.str() ) + "\n";
        ok = false;
    }
    const nc_color desc_color = sel_vehicle_part->is_broken() ? c_dark_gray : c_light_gray;
    sel_vehicle_part->info().format_description( nmsg, desc_color, getmaxx( w_msg ) - 4 );

    msg = colorize( nmsg, c_light_gray );
    return ok || get_avatar().has_trait( trait_DEBUG_HS );
}

bool veh_interact::confirm_remove_part( task_reason reason, int part,
                                        const Character &player_character )
{
    switch( reason ) {
        case task_reason::LOW_MORALE:
            msg = _( "Your morale is too low to construct…" );
            return false;
        case task_reason::LOW_LIGHT:
            msg = _( "It's too dark to see what you are doing…" );
            return false;
        case task_reason::NOT_FREE:
            msg = _( "You cannot remove that part while something is attached to it." );
            return false;
        case task_reason::MOVING_VEHICLE:
            msg = _( "Better not remove something while driving." );
            return false;
        default:
            break;
    }
    if( ccb::domains::vehicles::kinematics::would_removal_prevent_flyable(
            *( veh ), veh->part( part ), player_character ) ) {
        if( !query_yn( _( "Removing this part will mean that this vehicle is no longer "
                          "flightworthy.  Continue?" ) ) ) {
            return false;
        }
        flight_loss_confirmed = true;
        if( !cata_mp::is_client_mode() ) {
            ccb::domains::vehicles::kinematics::set_flyable( *( veh ), false );
        }
    }
    for( const Character *helper : ccb::domains::character::get_crafting_helpers( player_character ) ) {
        add_msg( m_info, _( "%s helps with this task…" ), helper->get_name() );
    }
    sel_cmd = VEHICLE_REMOVE;
    return true;
}

void veh_interact::do_remove( map &here )
{
    flight_loss_confirmed = false;
    task_reason reason = cant_do( here, VEHICLE_REMOVE );
    if( reason == task_reason::INVALID_TARGET ) {
        msg = _( "No parts here." );
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Choose a part here to remove:" );
    restore_on_out_of_scope prev_remove_info( std::move( remove_info ) );
    remove_info = std::make_unique<remove_info_t>();

    avatar &player_character = get_avatar();
    int pos = 0;
    for( size_t i = 0; i < parts_here.size(); i++ ) {
        if( can_remove_part( here, parts_here[ i ], player_character ) ) {
            pos = i;
            break;
        }
    }
    msg.reset();

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );
    restore_on_out_of_scope prev_overview_enable( overview_enable );
    restore_on_out_of_scope prev_hilight_part( highlight_part );

    while( true ) {
        int part = parts_here[ pos ];
        bool can_remove = can_remove_part( here, part, player_character );
        overview_enable = [this, part]( const map &, const vehicle_part & pt ) {
            return &pt == &veh->part( part );
        };
        highlight_part = pos;
        calc_overview( here );
        ui_manager::redraw();

        const std::string action = main_context.handle_input();
        msg.reset();
        if( can_remove && ( action == "REMOVE" || action == "CONFIRM" ) ) {
            if( !confirm_remove_part( reason, part, player_character ) ) {
                veh->recalculate_enchantment_cache();
                return;
            }
            break;
        } else if( action == "QUIT" ) {
            break;
        } else {
            move_in_list( pos, action, parts_here.size() );
        }
    }
    veh->recalculate_enchantment_cache();
}

void veh_interact::do_siphon( map &here )
{
    switch( cant_do( here, VEHICLE_SIPHON ) ) {
        case task_reason::INVALID_TARGET:
            msg = _( "The vehicle has no liquid fuel left to siphon." );
            return;
        case task_reason::LACK_TOOLS:
            msg = _( "You need a <color_red>hose</color> to siphon liquid fuel." );
            return;
        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't siphon from a moving vehicle." );
            return;
        default:
            break;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Select part to siphon:" );

    auto sel = [this]( const map &, const vehicle_part & pt ) {
        return !veh->is_part_locked_or_covered( veh->index_of_part( &pt ) ) &&
               pt.is_tank() && !pt.base.empty() &&
               pt.base.only_item().made_of( phase_id::LIQUID );
    };

    auto act = [&]( map & here, const vehicle_part & pt ) {
        on_out_of_scope restore_ui( [&]() {
            hide_ui( here, false );
        } );
        hide_ui( here, true );
        if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            return cata_mp::client_siphon_vehicle( get_player_character(), here, *veh, pt );
        } ) ) {
            return;
        }
        const item &base = pt.get_base();
        const int idx = veh->index_of_part( &pt );
        item liquid( ccb::domains::items::legacy_front( base ) );
        const int liq_charges = liquid.charges;
        liquid_dest_opt liquid_target;
        if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            return liquid_handler::handle_liquid(
                get_player_character(), liquid, liquid_target, nullptr, 1, nullptr, veh, idx );
        } ) ) {
            ccb::domains::vehicles::fuel::drain( *( veh ), here, idx, liq_charges - liquid.charges );
        }
    };

    overview( here, sel, act );
}

bool veh_interact::do_unload( map &here )
{
    switch( cant_do( here, VEHICLE_UNLOAD ) ) {
        case task_reason::INVALID_TARGET:
            msg = _( "The vehicle has no solid fuel left to remove." );
            return false;
        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't unload from a moving vehicle." );
            return false;
        default:
            break;
    }

    ccb::legacy_frontends::menus::veh_interact_detail::act_vehicle_unload_fuel( here, veh );
    return true;
}

void veh_interact::do_assign_crew( map &here )
{
    if( cant_do( here, VEHICLE_ASSIGN_CREW ) != task_reason::CAN_DO ) {
        msg = _( "Need at least one seat and an ally to assign crew members." );
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Assign crew positions:" );

    auto sel = []( const map &, const vehicle_part & pt ) {
        return pt.is_seat();
    };

    auto act = [&]( map & here, vehicle_part & pt ) {
        const int index = veh->index_of_part( &pt );
        const int64_t uid = pt.get_base().uid().get_value();
        const auto target = veh->get_safe_reference();
        uilist menu;
        menu.text = _( "Select crew member" );

        if( pt.crew( g != nullptr ? &g->runtime() : nullptr ) ) {
            menu.addentry( 0, true, 'c', _( "Clear assignment" ) );
        }
        for( const npc *e : g->allies() ) {
            menu.addentry( e->getID().get_value(), true, -1, e->get_name() );
        }

        menu.query();
        if( menu.ret < 0 || !target || index < 0 || index >= target->part_count() ) {
            return;
        }
        vehicle_part &selected = target->part( index );
        if( selected.removed || selected.get_base().uid().get_value() != uid ) {
            return;
        }
        vehicle_management_selection choice;
        choice.operation = "crew";
        choice.crew = character_id( menu.ret );
        if( cata_mp::client_manage_vehicle( get_player_character(), here, *target, choice, &selected ) ) {
            return;
        }
        if( menu.ret == 0 ) {
            selected.unset_crew();
        } else if( const npc *member = g->critter_by_id<npc>( choice.crew ) ) {
            target->assign_seat( selected, *member );
        }
    };

    overview( here, sel, act );
}

void veh_interact::do_rename()
{
    const auto target = veh->get_safe_reference();
    string_input_popup_imgui popup( 34, veh->name, _( "Enter new vehicle name:" ) );
    const std::string name = popup.query();
    if( !target || name.empty() || popup.cancelled() ) {
        return;
    }
    vehicle_management_selection choice;
    choice.operation = "rename";
    choice.text = name;
    if( !cata_mp::client_manage_vehicle( get_player_character(), get_map(), *target, choice ) ) {
        target->rename( name );
    }
}

void veh_interact::do_relabel( map &here )
{
    if( cant_do( here, VEHICLE_RELABEL ) == task_reason::INVALID_TARGET ) {
        msg = _( "There are no parts here to label." );
        return;
    }

    const vpart_position vp( *veh, cpart );
    const int index = cpart;
    const int64_t uid = veh->part( index ).get_base().uid().get_value();
    const auto target = veh->get_safe_reference();
    string_input_popup_imgui popup( 34, vp.get_label().value_or( "" ), _( "New label:" ) );
    const std::string text = popup.query();
    if( popup.cancelled() || !target || index < 0 || index >= target->part_count() ) {
        return;
    }
    const vehicle_part &part = target->part( index );
    if( part.removed || part.get_base().uid().get_value() != uid ) {
        return;
    }
    vehicle_management_selection choice;
    choice.operation = "relabel";
    choice.text = text;
    if( !cata_mp::client_manage_vehicle( get_player_character(), here, *target, choice, &part ) ) {
        vpart_position( *target, index ).set_label( text );
    }
}

void act_vehicle_siphon( map &here, vehicle *veh )
{
    bool has_liquid = false;
    for( const vpart_reference &vp : veh->get_any_parts( VPFLAG_FLUIDTANK ) ) {
        if( vp.part().contains_liquid() ) {
            has_liquid = true;
            break;
        }
    }
    if( !has_liquid ) {
        add_msg( m_info, _( "The vehicle has no liquid fuel left to siphon." ) );
        return;
    }

    std::string title = _( "Select tank to siphon:" );
    auto sel = []( const map &, const vehicle_part & pt ) {
        return pt.contains_liquid();
    };
    if( const std::optional<vpart_reference> tank = veh_interact::select_part( here, *veh, sel,
        title ) ) {
        if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            return cata_mp::client_siphon_vehicle( get_player_character(), here, *veh, tank->part() );
        } ) ) {
            return;
        }
        item liquid( tank->part().get_base().only_item() );
        const int liq_charges = liquid.charges;
        liquid_dest_opt liquid_target;
        if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            return liquid_handler::handle_liquid(
                get_player_character(), liquid, liquid_target, nullptr, 1, nullptr, veh,
                tank->part_index() );
        } ) ) {
            ccb::domains::vehicles::fuel::drain( *( veh ), here, tank->part_index(),
                                                 liq_charges - liquid.charges );
            ccb::domains::vehicles::kinematics::invalidate_mass( *( veh ) );
        }
    }
}

namespace ccb::legacy_frontends::menus::veh_interact_detail
{
void act_vehicle_unload_fuel( map &here, vehicle *veh )
{
    std::vector<itype_id> fuels;
    for( auto &e : veh->fuels_left() ) {
        const itype *type = item::find_type( e.first );
        if( e.first == fuel_type_battery || type->phase != phase_id::SOLID ||
            ( e.first == itype_plut_cell && e.second < PLUTONIUM_CHARGES ) ) {
            continue;
        }
        fuels.push_back( e.first );
    }
    if( fuels.empty() ) {
        add_msg( m_info, _( "The vehicle has no solid fuel left to remove." ) );
        return;
    }
    itype_id fuel;
    if( fuels.size() > 1 ) {
        uilist smenu;
        smenu.text = _( "Remove what?" );
        for( const itype_id &entry : fuels ) {
            smenu.addentry( item::nname( entry ) );
        }
        smenu.query();
        if( smenu.ret < 0 || static_cast<size_t>( smenu.ret ) >= fuels.size() ) {
            add_msg( m_info, _( "Never mind." ) );
            return;
        }
        fuel = fuels[smenu.ret];
    } else {
        fuel = fuels.front();
    }

    Character &who = get_player_character();
    vehicle_management_selection choice;
    choice.operation = "unload_fuel";
    choice.fuel = fuel;
    if( !cata_mp::client_manage_vehicle( who, here, *veh, choice ) ) {
        veh_utils::unload_solid_fuel( who, here, *veh, fuel );
    }
}
} // namespace ccb::legacy_frontends::menus::veh_interact_detail
