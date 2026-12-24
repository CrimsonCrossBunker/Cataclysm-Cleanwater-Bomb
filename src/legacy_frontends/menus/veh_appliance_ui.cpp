#include "legacy_frontends/menus/veh_appliance_ui.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "activities/actor_defs_vehicle_leisure.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/pimpl.h"
#include "domains/items/handle_liquid.h"
#include "item.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/color.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_power_connection.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_work_types.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "game.h"
#include "imgui/imgui.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

namespace
{
const itype_id app_fuel_type_battery( "battery" );
const itype_id app_itype_power_cord( "power_cord" );
const quality_id app_qual_HOSE( "HOSE" );
const trait_id app_trait_DEBUG_HS( "DEBUG_HS" );
const std::string app_flag_WIRING( "WIRING" );
const int app_win_width = 60;

#if defined(TILES)
bool app_showing_connections = true;

void draw_imgui_line( point start, point end, uint32_t line_color, float width )
{
    ImGui::GetBackgroundDrawList()->AddLine(
    {static_cast<float>( start.x ), static_cast<float>( start.y )},
    {static_cast<float>( end.x ), static_cast<float>( end.y )},
    line_color,
    width
    );
}

void draw_connection_lines( point start, point end )
{
    const uint32_t line_color = IM_COL32( 245, 255, 55, 200 );
    const uint32_t line_border_color = IM_COL32( 0, 0, 0, 255 );
    const float line_width = 4.0f;

    draw_imgui_line( start, end, line_border_color, line_width * 3 );
    draw_imgui_line( start, end, line_color, line_width );
}

void draw_appliance_connections( vehicle *veh )
{
    if( !app_showing_connections ) {
        return;
    }
    const map &here = get_map();
    const point mid_tile_offset( tilecontext->get_tile_width() / 2,
                                 tilecontext->get_tile_height() / 2 );
    point start = tilecontext->player_to_screen( veh->bub_part_pos( here,
                  veh->part( 0 ) ).xy() ) + mid_tile_offset;

    for( const auto &other_vehicle : ccb::domains::vehicles::power_grid::search_connected_vehicles( *
            ( veh ),  here ) ) {
        vehicle *that_veh = other_vehicle.first;
        point end = tilecontext->player_to_screen( that_veh->bub_part_pos( here,
                    that_veh->part( 0 ) ).xy() ) + mid_tile_offset;
        draw_connection_lines( start, end );
    }

    for( vpart_reference some_part : veh->get_all_parts() ) {
        point end = tilecontext->player_to_screen( veh->bub_part_pos( here,
                    some_part.part() ).xy() ) + mid_tile_offset;
        draw_connection_lines( start, end );
    }
}

void toggle_connections_visibility()
{
    app_showing_connections = !app_showing_connections;
}
#endif

bool has_battery_in_grid( map &here, vehicle *veh )
{
    return !ccb::domains::vehicles::power_grid::search_connected_batteries( *( veh ),  here ).empty();
}

vehicle_part *app_pick_part( const std::vector<vehicle_part *> &parts,
                             const std::string &query_msg )
{
    if( parts.empty() ) {
        return nullptr;
    }
    vehicle_part *pt = parts.front();
    if( parts.size() > 1 ) {
        uilist pt_sel( query_msg, {} );
        for( const vehicle_part *vpr : parts ) {
            std::string enttxt;
            std::string vname = vpr->name();
            if( !vpr->ammo_current().is_null() && vpr->ammo_current() != app_fuel_type_battery &&
                !vpr->get_base().empty() ) {
                units::volume mult = 250_ml / item::find_type(
                                         vpr->ammo_current() )->stack_size;
                double vcur = to_liter( vpr->ammo_remaining( ) * mult );
                double vmax = to_liter( vpr->ammo_capacity( vpr->get_base().only_item().ammo_type() ) * mult );
                enttxt = string_format( _( "%1$s (%2$.1f/%3$.1fL %4$s)" ), vname, round_up( vcur, 1 ),
                                        round_up( vmax, 1 ), item::nname( vpr->ammo_current() ) );
            } else {
                enttxt = vname;
            }
            pt_sel.addentry( enttxt );
        }
        pt_sel.query();
        int sel = pt_sel.ret;
        if( sel < 0 || static_cast<size_t>( sel ) >= parts.size() ) {
            return nullptr;
        }
        pt = parts[sel];
    }
    return pt;
}
} // namespace

void veh_app_interact::run( map &here, vehicle &veh, const point_rel_ms &p )
{
    veh_app_interact ap( veh, p );
    ap.app_loop( here );
}

veh_app_interact::veh_app_interact( vehicle &veh, const point_rel_ms &p )
    : a_point( p ), veh( &veh ), ctxt( "APP_INTERACT", keyboard_mode::keycode )
{
    ctxt.register_directions();
    ctxt.register_action( "REFILL" );
    ctxt.register_action( "SIPHON" );
    ctxt.register_action( "RENAME" );
    ctxt.register_action( "REMOVE" );
    ctxt.register_action( "MERGE" );
    ctxt.register_action( "DISCONNECT_GRID" );
#if defined( TILES )
    ctxt.register_action( "TOGGLE_CONNECTION_VISIBILITY" );
#endif
}

void veh_app_interact::init_ui_windows( map &here )
{
    imenu.reset();
    populate_app_actions( here );

    int height_info = ccb::domains::vehicles::fuel::get_printable_fuel_types( *( veh ),
                      here ).size() + 2;

    if( !has_battery_in_grid( here, veh ) ) {
        height_info++;
    }
    if( !veh->batteries.empty() ) {
        height_info++;
    }
    if( !veh->reactors.empty() ) {
        height_info++;
    }
    if( !veh->wind_turbines.empty() ) {
        height_info++;
    }
    if( !veh->solar_panels.empty() ) {
        height_info++;
    }
    if( !veh->water_wheels.empty() ) {
        height_info++;
    }
    if( !veh->alternators.empty() ) {
        height_info++;
    }
    if( !veh->accessories.empty() ) {
        height_info++;
    }
    const int height_input = app_actions.size();
    const int win_height = height_info + 2;
    const int full_height = win_height + height_input;

    point topleft( TERMX / 2 - app_win_width / 2, TERMY / 2 - full_height / 2 );

    ImVec2 text_metrics = { ImGui::CalcTextSize( "X" ).x, ImGui::GetTextLineHeight() };
    ImVec2 origin = text_metrics * ImVec2{ static_cast<float>( topleft.x ), static_cast<float>( topleft.y + win_height ) };
    ImVec2 size = text_metrics * ImVec2{ static_cast<float>( app_win_width ), static_cast<float>( height_input ) };
    imenu.desired_bounds = { origin.x,
                             origin.y,
                             size.x,
                             -1,
                           };

    imenu.allow_cancel = true;
    imenu.border_color = c_white;
    imenu.setup();
}

std::string veh_app_interact::draw_info_imgui_header( map &here )
{
    if( !has_battery_in_grid( here, veh ) ) {
        return colorize( _( "Appliance has no connection to a battery." ), c_light_red );
    }

    std::string ret = ccb::domains::vehicles::fuel::print_fuel_indicators( *( veh ),  here, 0 );

    if( !veh->batteries.empty() ) {
        std::pair<int, int> battery = ccb::domains::vehicles::power_grid::battery_power_level( *( veh ) );
        nc_color batt_col = c_yellow;
        if( battery.second > 0 ) {
            batt_col = battery.first == 0 ? c_light_red :
                       battery.first == battery.second ? c_light_green : c_yellow;
        }
        ret += colorize( string_format( _( "Onboard battery power: " ) ), c_white );
        ret += colorize( string_format( "%d/%d", battery.first, battery.second ), batt_col );
    }

    auto print_charge = []( const std::string & lbl, units::power rate, std::string & out ) {
        std::string rstr;
        if( rate > 10_kW || rate < -10_kW ) {
            rstr = string_format( _( "%+4.1f kW" ), units::to_watt( rate ) / 1000.f );
        } else {
            rstr = string_format( _( "%+4.1f W" ), units::to_milliwatt( rate ) / 1000.f );
        }
        nc_color rcol = rate < 0_W ? c_light_red :
                        rate > 0_W ? c_light_green : c_yellow;
        out += colorize( lbl, c_white );
        out += colorize( rstr, rcol );
        out += "\n";
    };

    units::power grid_flow = 0_W;
    for( const std::pair<vehicle *const, float> &pair :
         ccb::domains::vehicles::power_grid::search_connected_vehicles( *( veh ),  here ) ) {
        grid_flow += pair.first->net_battery_charge_rate( here, /* include_reactors = */ true );
    }
    ret += "\n";
    print_charge( _( "Grid battery power flow: " ), grid_flow, ret );

    if( !veh->reactors.empty() ) {
        const units::power rate = ccb::domains::vehicles::power_grid::active_reactor_epower( *( veh ),
                                  here );
        print_charge( _( "Reactor power output: " ), rate, ret );
    }
    if( !veh->wind_turbines.empty() ) {
        units::power rate = ccb::domains::vehicles::power_grid::total_wind_epower( *( veh ),  here );
        print_charge( _( "Wind power output: " ), rate, ret );
    }
    if( !veh->solar_panels.empty() ) {
        units::power rate = ccb::domains::vehicles::power_grid::total_solar_epower( *( veh ),  here );
        print_charge( _( "Solar power output: " ), rate, ret );
    }
    if( !veh->water_wheels.empty() ) {
        units::power rate = ccb::domains::vehicles::power_grid::total_water_wheel_epower( *( veh ),  here );
        print_charge( _( "Water power output: " ), rate, ret );
    }
    if( !veh->alternators.empty() ) {
        units::power rate = ccb::domains::vehicles::power_grid::total_alternator_epower( *( veh ),  here );
        print_charge( _( "Alternator power output: " ), rate, ret );
    }
    if( !veh->accessories.empty() || veh->has_part( "RECHARGE" ) ) {
        units::power rate = ccb::domains::vehicles::power_grid::total_accessory_epower( *
                            ( veh ) ) + veh->recharge_epower_this_turn;
        print_charge( _( "Appliance power consumption: " ), rate, ret );
    }

    return ret;
}

bool veh_app_interact::can_refill( )
{
    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        if( vpr.part().can_reload( ) ) {
            return true;
        }
    }
    return false;
}

bool veh_app_interact::can_siphon()
{
    for( const vpart_reference &vpr : veh->get_any_parts( VPFLAG_FLUIDTANK ) ) {
        if( vpr.part().get_base().has_item_with( []( const item & it ) {
        return it.made_of( phase_id::LIQUID );
        } ) ) {
            return get_player_character().has_quality( app_qual_HOSE );
        }
    }
    return false;
}

void veh_app_interact::refill( )
{
    std::vector<vehicle_part *> ptlist;
    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        if( vpr.part().can_reload( ) ) {
            ptlist.emplace_back( &vpr.part() );
        }
    }
    vehicle_part *pt = app_pick_part( ptlist, _( "Which part to refill?" ) );
    if( pt == nullptr ) {
        return;
    }

    const auto validate = [&]( const item & source ) {
        return can_refill_vehicle_part( *pt, source );
    };

    item_location target = g->inv_map_splice( validate, string_format( _( "Refill %s" ), pt->name() ),
                           1 );
    if( target ) {
        if( cata_mp::is_client_mode() ) {
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                cata_mp::client_start_vehicle_work( get_map(), VEHICLE_REFILL, *veh, pt->mount_pos3(),
                                                    pt->info(), pt, target );
            } );
            return;
        }
        const point_rel_ms q = ccb::domains::vehicles::topology::coord_translate( *( veh ),  pt->mount );
        tripoint_abs_ms mount_adjusted = veh->pos_abs() + q;
        Character &you = get_player_character();
        you.set_moves( 0 );
        you.assign_activity(
            vehicle_activity_actor( VEHICLE_REFILL, 5_minutes, veh, mount_adjusted,
                                    tripoint_rel_ms( a_point, 0 ), veh->index_of_part( pt ), pt->info().id, target ) );
    }
}

void veh_app_interact::siphon( map &here )
{
    std::vector<vehicle_part *> ptlist;
    for( const vpart_reference &vpr : veh->get_any_parts( VPFLAG_FLUIDTANK ) ) {
        if( vpr.part().get_base().has_item_with( []( const item & it ) {
        return it.made_of( phase_id::LIQUID );
        } ) ) {
            ptlist.emplace_back( &vpr.part() );
        }
    }
    vehicle_part *pt = app_pick_part( ptlist, _( "Which part to siphon from?" ) );
    if( pt == nullptr ) {
        return;
    }

    if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
    return cata_mp::client_siphon_vehicle( get_player_character(), here, *veh, *pt );
    } ) ) {
        return;
    }

    const item &base = pt->get_base();
    const int idx = veh->index_of_part( pt );
    item liquid( ccb::domains::items::legacy_front( base ) );
    const int liq_charges = liquid.charges;
    liquid_dest_opt liquid_target;

    if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
    return liquid_handler::handle_liquid(
               get_player_character(), liquid, liquid_target, nullptr, 1, nullptr, veh, idx );
    } ) ) {
        ccb::domains::vehicles::fuel::drain( *( veh ),  here, idx, liq_charges - liquid.charges );
    }
}

void veh_app_interact::rename()
{
    const auto target = veh->get_safe_reference();
    string_input_popup_imgui popup( 34, "", _( "Enter new appliance name:" ) );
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

void veh_app_interact::remove( map &here )
{
    const tripoint_abs_ms a_point_abs( ccb::domains::vehicles::topology::mount_to_tripoint_abs( *
                                       ( veh ),  a_point ) );

    vehicle_part *vp;
    if( auto sel_part = here.veh_at( a_point_abs ).part_with_feature( VPFLAG_APPLIANCE, false ) ) {
        vp = &sel_part->part();
    } else {
        int const part = veh->part_at( ccb::domains::vehicles::topology::coord_translate( *( veh ),
                                       a_point ) );
        vp = &veh->part( part >= 0 ? part : 0 );
    }
    const vpart_info &vpinfo = vp->info();
    const requirement_data reqs = vpinfo.removal_requirements();
    Character &you = get_player_character();
    const temp_crafting_inventory &inv = you.crafting_inventory();
    std::string msg;
    bool can_remove = reqs.can_make_with_inventory( &you, inv, is_crafting_component );
    if( !can_remove ) {
        msg += _( "Insufficient components/tools!\n" );
        msg += reqs.list_missing();
    }

    time_duration time = vpinfo.removal_time( you );
    if( you.has_trait( app_trait_DEBUG_HS ) ) {
        can_remove = true;
        time = 1_seconds;
    }

    if( !can_remove ) {
        popup( msg );
    } else if( query_yn( _( "Are you sure you want to take down the %s?" ), veh->name ) ) {
        if( cata_mp::is_client_mode() ) {
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                cata_mp::client_start_vehicle_work( here, VEHICLE_REMOVE_APPLIANCE, *veh, vp->mount_pos3(),
                                                    vpinfo, vp, item_location() );
            } );
            return;
        }
        you.set_moves( 0 );
        you.assign_activity( vehicle_activity_actor( VEHICLE_REMOVE_APPLIANCE, time, veh,
                             a_point_abs, tripoint_rel_ms( a_point, 0 ), veh->index_of_part( vp ), vpinfo.id ) );
    }
}

bool veh_app_interact::can_disconnect()
{
    return ccb::domains::vehicles::topology::can_separate_from_grid( *( veh ),  a_point );
}

void veh_app_interact::disconnect( map &here )
{
    Character &who = get_player_character();
    const int index = veh->part_displayed_at( a_point, true );
    if( index < 0 ) {
        return;
    }
    vehicle_management_selection choice;
    choice.operation = "disconnect_grid";
    if( !cata_mp::client_manage_vehicle( who, here, *veh, choice, &veh->part( index ) ) ) {
        ccb::domains::vehicles::topology::separate_from_grid( *( veh ),  here, a_point, who );
        ccb::domains::character::pause( who );
    }
}

void veh_app_interact::plug( map &here )
{
    if( cata_mp::is_client_mode() ) {
        Character &who = get_player_character();
        if( !cata_mp::is_client_waiting_for_ack() ) {
            if( const auto selection = query_appliance_connection( who, here, *veh, a_point ) ) {
                cata_mp::client_plug_appliance( *selection );
            }
        }
        return;
    }
    const int part = veh->part_at( ccb::domains::vehicles::topology::coord_translate( *( veh ),
                                   a_point ) );
    if( part < 0 ) {
        return;
    }
    const tripoint_bub_ms pos = veh->bub_part_pos( here, part );
    item cord( app_itype_power_cord );
    if( !ccb::domains::items::link_to( cord,  *veh, a_point, link_state::automatic ).success() ) {
        return;
    }
    if( cord.get_use( "link_up" ) ) {
        cord.type->get_use( "link_up" )->call( &get_player_character(), cord, pos );
    }
}

void veh_app_interact::hide()
{
    for( const int index : veh->parts_at_relative( a_point, true ) ) {
        vehicle_part &part = veh->part( index );
        if( part.removed || part.is_fake || !part.info().has_flag( app_flag_WIRING ) ) {
            continue;
        }
        vehicle_management_selection choice;
        choice.operation = "hide_wiring";
        choice.hidden = !part.hidden;
        if( !cata_mp::client_manage_vehicle( get_player_character(), get_map(), *veh, choice, &part ) ) {
            part.hidden = choice.hidden;
        }
        return;
    }
}

void veh_app_interact::populate_app_actions( map &here )
{
    vehicle_part *vp;
    const tripoint_abs_ms a_point_abs( ccb::domains::vehicles::topology::mount_to_tripoint_abs( *
                                       ( veh ),  a_point ) );
    if( auto sel_part = here.veh_at( a_point_abs ).part_with_feature( VPFLAG_APPLIANCE, false ) ) {
        vp = &sel_part->part();
    } else {
        const int part = veh->part_at( ccb::domains::vehicles::topology::coord_translate( *( veh ),
                                       a_point ) );
        vp = &veh->part( part >= 0 ? part : 0 );
    }

    const std::string ctxt_letters = ctxt.get_available_single_char_hotkeys();
    imenu.entries.clear();
    imenu.title = veh->name;
    imenu.text = draw_info_imgui_header( here );
    app_actions.clear();

    app_actions.emplace_back( [this]() {
        refill( );
    } );
    imenu.addentry( -1, can_refill( ), ctxt.keys_bound_to( "REFILL" ).front(),
                    ctxt.get_action_name( "REFILL" ) );
    app_actions.emplace_back( [&here, this]() {
        siphon( here );
    } );
    imenu.addentry( -1, can_siphon(), ctxt.keys_bound_to( "SIPHON" ).front(),
                    ctxt.get_action_name( "SIPHON" ) );
    app_actions.emplace_back( [this]() {
        rename();
    } );
    imenu.addentry( -1, true, ctxt.keys_bound_to( "RENAME" ).front(),
                    ctxt.get_action_name( "RENAME" ) );
    app_actions.emplace_back( [&here, this]() {
        remove( here );
    } );
    imenu.addentry( -1, ccb::domains::vehicles::topology::can_unmount( *( veh ),  *vp, true ).success(),
                    ctxt.keys_bound_to( "REMOVE" ).front(),
                    ctxt.get_action_name( "REMOVE" ) );
    app_actions.emplace_back( [&here, this]() {
        plug( here );
    } );
    imenu.addentry( -1, true, ctxt.keys_bound_to( "PLUG" ).front(),
                    string_format( "%s%s", ctxt.get_action_name( "PLUG" ),
                                   veh->is_powergrid() ? _( " / merge power grid" ) : "" ) );
#if defined(TILES)
    app_actions.emplace_back( []() {
        toggle_connections_visibility();
    } );
    imenu.addentry( -1, true, ctxt.keys_bound_to( "TOGGLE_CONNECTION_VISIBILITY" ).front(),
                    ctxt.get_action_name( "TOGGLE_CONNECTION_VISIBILITY" ) );

    if( use_tiles && vp->info().has_flag( app_flag_WIRING ) ) {
        app_actions.emplace_back( [this]() {
            hide();
        } );
        imenu.addentry( -1, true, 0, _( "Hide/Unhide wiring" ) );
    }
#endif

    if( veh->is_powergrid() && veh->part_count() > 1 && !vp->info().has_flag( VPFLAG_WALL_MOUNTED ) ) {
        app_actions.emplace_back( [&here, this]() {
            disconnect( here );
            veh = nullptr;
        } );
        const bool can_disc = can_disconnect();
        imenu.addentry_desc( -1, can_disc, ctxt.keys_bound_to( "DISCONNECT_GRID" ).front(),
                             ctxt.get_action_name( "DISCONNECT_GRID" ), can_disc ? "" : _( "Remove other cables first" ) );
    }

    veh_menu menu( veh, "IF YOU SEE THIS IT IS A BUG" );
    ccb::domains::vehicles::interaction::build_interact_menu( *( veh ),  menu, &here,
            ccb::domains::vehicles::topology::mount_to_tripoint( *( veh ),  &here, a_point ), false );
    const std::vector<veh_menu_item> items = menu.get_items();
    for( size_t i = 0; i < items.size(); i++ ) {
        const veh_menu_item &it = items[i];
        const char hotkey = i < ctxt_letters.size() ? ctxt_letters[i] : 0;
        imenu.addentry( -1, it._enabled, hotkey, it._text );
        app_actions.emplace_back( it._on_submit );
    }
}

shared_ptr_fast<ui_adaptor> veh_app_interact::create_or_get_ui_adaptor( map &here )
{
    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if( !current_ui ) {
        ui = current_ui = make_shared_fast<ui_adaptor>();
        current_ui->on_screen_resize( [&here, this]( ui_adaptor & cui ) {
            init_ui_windows( here );
            cui.position_from_window( catacurses::stdscr );
        } );
        current_ui->mark_resize();
#if defined(TILES)
        current_ui->on_redraw( [this]( const ui_adaptor & ) {
            draw_appliance_connections( veh );
        } );
#endif
    }
    return current_ui;
}

void veh_app_interact::app_loop( map &here )
{
    bool done = false;
    Character &you = get_player_character();
    while( !done ) {
        {
            ui.reset();
            shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );
            ui_manager::redraw();
            shared_ptr_fast<uilist_impl> input_ui = imenu.create_or_get_ui();
            imenu.query();
        }

        int ret = imenu.ret;
        if( ret < 0 || static_cast<size_t>( ret ) >= imenu.entries.size() ) {
            done = true;
        } else if( imenu.entries[ret].enabled ) {
            app_actions[ret]();
        }
        if( veh == nullptr || you.mind().activity ) {
            done = true;
        }
    }
}
