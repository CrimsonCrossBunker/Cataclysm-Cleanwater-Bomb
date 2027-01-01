#include "legacy_frontends/menus/veh_interact.h"
#include "legacy_frontends/menus/veh_interact_internal.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activities/actor_defs_vehicle_leisure.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "domains/character/pimpl.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/game/sim_world.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/itype.h"
#include "item.h"
#include "domains/map/point.h"
#include "domains/npc/faction.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/input_enums.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_work_types.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/veh_shape.h"
#include "legacy_frontends/menus/veh_interact_internal.h"
#include "legacy_frontends/menus/vehicle_ui.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "domains/character/skill.h"

namespace
{
const faction_id faction_no_faction( "no_faction" );

void draw_scrolled_msg( const catacurses::window &w_msg, const std::string &msg_text,
                        int &w_msg_scroll_offset )
{
    const int height = catacurses::getmaxy( w_msg );
    const int width = catacurses::getmaxx( w_msg ) - 2;

    std::vector<std::string> buffer;
    std::istringstream msg_stream( msg_text );
    while( !msg_stream.eof() ) {
        std::string line;
        getline( msg_stream, line );
        if( utf8_width( line ) <= width ) {
            buffer.emplace_back( line );
        } else {
            std::vector<std::string> folded = foldstring( line, width );
            std::copy( folded.begin(), folded.end(), std::back_inserter( buffer ) );
        }
    }

    const int pages = static_cast<int>( buffer.size() / ( height - 2 ) );
    w_msg_scroll_offset = clamp( w_msg_scroll_offset, 0, pages );
    for( int line = 0; line < height; ++line ) {
        const int idx = w_msg_scroll_offset * ( height - 1 ) + line;
        if( static_cast<size_t>( idx ) >= buffer.size() ) {
            break;
        }
        nc_color dummy = c_unset;
        print_colored_text( w_msg, point( 1, line ), dummy, c_unset, buffer[idx] );
    }
}

bool handle_main_loop_scroll_or_nav( map &here, const std::string &action,
                                     int description_scroll_lines,
                                     const std::function<void( map &, int )> &change_deck_fn,
                                     const std::function<void( map &, const point_rel_ms &, int )> &move_cursor_fn,
                                     const std::function<void( map &, int )> &move_fuel_fn,
                                     const std::function<void( int )> &move_overview_fn )
{
    if( action == "VEHICLE_DECK_UP" || action == "VEHICLE_DECK_DOWN" ) {
        change_deck_fn( here, action == "VEHICLE_DECK_UP" ? 1 : -1 );
        return true;
    }
    if( action == "FUEL_LIST_DOWN" ) {
        move_fuel_fn( here, 1 );
        return true;
    }
    if( action == "FUEL_LIST_UP" ) {
        move_fuel_fn( here, -1 );
        return true;
    }
    if( action == "OVERVIEW_DOWN" ) {
        move_overview_fn( 1 );
        return true;
    }
    if( action == "OVERVIEW_UP" ) {
        move_overview_fn( -1 );
        return true;
    }
    if( action == "DESC_LIST_DOWN" ) {
        move_cursor_fn( here, point_rel_ms::zero, 1 );
        return true;
    }
    if( action == "DESC_LIST_UP" ) {
        move_cursor_fn( here, point_rel_ms::zero, -1 );
        return true;
    }
    if( action == "PAGE_DOWN" ) {
        move_cursor_fn( here, point_rel_ms::zero, description_scroll_lines );
        return true;
    }
    if( action == "PAGE_UP" ) {
        move_cursor_fn( here, point_rel_ms::zero, -description_scroll_lines );
        return true;
    }
    return false;
}
} // namespace

namespace ccb::legacy_frontends::menus::veh_interact_detail
{
std::string status_color( bool status )
{
    return status ? "<color_green>" : "<color_red>";
}

std::string health_color( bool status )
{
    return status ? "<color_light_green>" : "<color_light_red>";
}

bool can_refill_part( const map &, const vehicle_part &pt )
{
    return pt.can_reload();
}
} // namespace ccb::legacy_frontends::menus::veh_interact_detail

void veh_interact::assign_activity( map &here )
{
    const vehicle_part *pt = sel_vehicle_part;
    const vpart_info *vp = sel_vpart_info;
    avatar &player_character = get_avatar();

    if( sel_cmd == VEHICLE_SHAPE ) {
        if( !parts_here.empty() ) {
            const vpart_reference part_here( *veh, parts_here[0] );
            if( cata_mp::is_client_mode() ) {
                veh_shape( here, *veh ).start( part_here.pos_bub( here ) );
            } else {
                player_character.set_moves( 0 );
                player_character.assign_activity( veh_shape( here, *veh ).start( part_here.pos_bub( here ) ) );
            }
        }
        return;
    }

    if( sel_cmd == VEHICLE_QUIT || !vp || ( sel_cmd != VEHICLE_INSTALL && !pt ) ) {
        return;
    }

    if( cata_mp::is_client_mode() ) {
        const tripoint_rel_ms mount = sel_cmd == VEHICLE_INSTALL ?
                                      tripoint_rel_ms( -cursor_vp_mount, cursor_level ) : pt->mount_pos3();
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            cata_mp::client_start_vehicle_work( here, sel_cmd, *veh, mount, *vp, pt, refill_target,
                                                flight_loss_confirmed, fold_loss_confirmed );
        } );
        return;
    }

    const time_duration time = vehicle_work_duration( sel_cmd, player_character, *veh, *vp, pt );
    const vehicle_part *vpt = pt ? pt : &veh->part( 0 );
    player_character.set_moves( 0 );
    player_character.assign_activity(
        vehicle_activity_actor( sel_cmd, time, veh, veh->abs_part_pos( *vpt ),
                                tripoint_rel_ms( cursor_vp_mount, -cursor_level ), veh->index_of_part( vpt ), vp->id,
                                refill_target ) );
}

void veh_interact::run( map &here, vehicle &veh, const point_rel_ms &p, int deck )
{
    veh_interact vehint( here, veh, p );
    for( const vpart_reference &part : veh.get_all_parts() ) {
        if( part.mount_pos() == -p && part.pos_bub( here ).z() == get_avatar().posz() ) {
            vehint.cursor_level = part.part().mount_level;
            break;
        }
    }
    if( deck >= 0 && deck <= 10 ) {
        vehint.cursor_level = deck;
    }
    vehint.move_cursor( here, point_rel_ms::zero );
    vehint.do_main_loop( here );
    vehint.assign_activity( here );
}

std::optional<vpart_reference> veh_interact::select_part( map &here, const vehicle &veh,
        const part_selector &sel, const std::string &title )
{
    std::optional<vpart_reference> res = std::nullopt;
    const auto act = [&]( const map &, const vehicle_part & pt ) {
        res = vpart_reference( const_cast<vehicle &>( veh ), veh.index_of_part( &pt ) );
    };
    std::function<bool( const vpart_reference & )> sel_wrapper = [sel,
    &here]( const vpart_reference & vpr ) {
        return sel( here, vpr.part() );
    };

    const vehicle_part_range vpr = veh.get_all_parts();
    int opts = std::count_if( vpr.begin(), vpr.end(), sel_wrapper );

    if( opts == 1 ) {
        act( here, std::find_if( vpr.begin(), vpr.end(), sel_wrapper )->part() );
    } else if( opts != 0 ) {
        veh_interact vehint( here, const_cast<vehicle &>( veh ) );
        vehint.title = title.empty() ? _( "Select part" ) : title;
        vehint.overview( here, sel, act );
    }

    return res;
}

std::optional<std::string> veh_interact::service_installation_denial( const vehicle &veh,
        const point_rel_ms &mount, const vpart_info &vpart, int mount_level )
{
    return vehicle_service_installation_denial( veh, mount, vpart, mount_level );
}

std::optional<std::string> veh_interact::service_installation_position_denial( map &here,
        const vehicle &veh, const point_rel_ms &mount, const vpart_info &vpart, int mount_level )
{
    return vehicle_service_installation_position_denial( here, veh, mount, vpart, mount_level );
}

std::vector<point_rel_ms> veh_interact::service_installation_mounts( map &here, const vehicle &veh,
        const point_rel_ms &first, const point_rel_ms &second, const vpart_info &vpart,
        int mount_level )
{
    return vehicle_service_installation_mounts( here, veh, first, second, vpart, mount_level );
}

std::optional<std::string> veh_interact::service_removal_denial( const vehicle &veh,
        const int part_index )
{
    return vehicle_service_removal_denial( veh, part_index );
}

veh_interact::veh_interact( map &here, vehicle &veh, const point_rel_ms &p )
    : cursor_vp_mount( p ), veh( &veh ), main_context( "VEH_INTERACT", keyboard_mode::keycode )
{
    if( veh.is_subtile() ) {
        main_context.register_action( "TOGGLE_VEHICLE_PREVIEW_GRID" );
        main_context.register_action( "TOGGLE_VEHICLE_PREVIEW_ANCHORS" );
    }
    main_context.register_directions();
    main_context.register_action( "QUIT" );
    main_context.register_action( "INSTALL" );
    main_context.register_action( "REPAIR" );
    main_context.register_action( "MEND" );
    main_context.register_action( "REFILL" );
    main_context.register_action( "REMOVE" );
    main_context.register_action( "RENAME" );
    main_context.register_action( "SIPHON" );
    main_context.register_action( "UNLOAD" );
    main_context.register_action( "CHANGE_SHAPE" );
    main_context.register_action( "ASSIGN_CREW" );
    main_context.register_action( "RELABEL" );
    main_context.register_action( "PREV_TAB" );
    main_context.register_action( "NEXT_TAB" );
    main_context.register_action( "OVERVIEW_DOWN" );
    main_context.register_action( "OVERVIEW_UP" );
    main_context.register_action( "FUEL_LIST_DOWN" );
    main_context.register_action( "FUEL_LIST_UP" );
    main_context.register_action( "DESC_LIST_DOWN" );
    main_context.register_action( "DESC_LIST_UP" );
    main_context.register_action( "PAGE_DOWN" );
    main_context.register_action( "PAGE_UP" );
    main_context.register_action( "CONFIRM" );
    main_context.register_action( "SELECT" );
    main_context.register_action( "HELP_KEYBINDINGS" );
    main_context.register_action( "FILTER" );
    main_context.register_action( "VEHICLE_DECK_UP" );
    main_context.register_action( "VEHICLE_DECK_DOWN" );
    main_context.register_action( "ANY_INPUT" );

    count_durability();
    cache_tool_availability();
    move_cursor( here, point_rel_ms::zero );
}

veh_interact::~veh_interact() = default;

void veh_interact::allocate_windows()
{
    const point grid( point::south_east );
    const int grid_w = TERMX - 2;
    const int grid_h = TERMY - 2;

    const int mode_h = 1;
    const int name_h = 1;
    page_size = grid_h - ( mode_h + stats_h + name_h ) - 2;

    const int pane_y = grid.y + mode_h + 1;
    pane_w = ( grid_w / 3 ) - 1;
    disp_w = grid_w - ( pane_w * 2 ) - 2;
    const int disp_h = page_size * 0.45;
    const int parts_h = page_size - disp_h;
    const int parts_y = pane_y + disp_h;
    const int name_y = pane_y + page_size + 1;
    const int stats_y = name_y + name_h;
    const int list_x = grid.x + disp_w + 1;
    const int msg_x = list_x + pane_w + 1;
    const int details_y = name_y;
    const int details_x = list_x;
    const int details_h = 7;
    const int details_w = grid.x + grid_w - details_x;

    w_border = catacurses::newwin( TERMY, TERMX, point::zero );
    w_mode  = catacurses::newwin( mode_h, grid_w, grid );
    w_msg   = catacurses::newwin( page_size, pane_w, point( msg_x, pane_y ) );
    w_disp  = catacurses::newwin( disp_h, disp_w, point( grid.x, pane_y ) );
    w_parts = catacurses::newwin( parts_h, disp_w, point( grid.x, parts_y ) );
    w_list  = catacurses::newwin( page_size, pane_w, point( list_x, pane_y ) );
    w_name  = catacurses::newwin( name_h, grid_w, point( grid.x, name_y ) );
    w_details = catacurses::newwin( details_h, details_w, point( details_x, details_y ) );
    w_stats_1 = catacurses::newwin( stats_h, disp_w - 2, point( grid.x + 1, stats_y ) );
    w_stats_2 = catacurses::newwin( stats_h, pane_w - 2, point( grid.x + disp_w + 2, stats_y ) );
    w_stats_3 = catacurses::newwin( stats_h, pane_w - 2, point( grid.x + disp_w + pane_w + 3,
                                    stats_y ) );
}

bool veh_interact::format_reqs( std::string &msg, const requirement_data &reqs,
                                const std::map<skill_id, int> &skills, time_duration time,
                                bool installing ) const
{
    Character &player_character = get_player_character();
    const temp_crafting_inventory &inv = player_character.crafting_inventory();
    scoped_provider_quality_cache qualities( inv );
    const std::function<bool( const item & )> component_filter = installing ?
            veh_utils::is_installable_component : is_crafting_component;
    bool ok = reqs.can_make_with_inventory( &player_character, inv, component_filter, 1,
                                            craft_flags::none, false );

    msg += _( "<color_white>Time required:</color>\n" );
    msg += "> " + to_string_approx( time ) + "\n";

    msg += _( "<color_white>Skills required:</color>\n" );
    for( const auto &e : skills ) {
        bool hasSkill = player_character.get_knowledge_level( e.first ) >= e.second;
        if( !hasSkill ) {
            ok = false;
        }
        msg += string_format( _( "> %1$s%2$s %3$i</color>\n" ),
                              ccb::legacy_frontends::menus::veh_interact_detail::status_color( hasSkill ),
                              e.first.obj().name(), e.second );
    }
    if( skills.empty() ) {
        msg += string_format( "> %1$s%2$s</color>",
                              ccb::legacy_frontends::menus::veh_interact_detail::status_color( true ),
                              _( "NONE" ) ) + "\n";
    }

    auto comps = reqs.get_folded_components_list( &player_character, getmaxx( w_msg ) - 2, c_white, inv,
                 component_filter );
    for( const std::string &line : comps ) {
        msg += line + "\n";
    }
    auto tools = reqs.get_folded_tools_list( &player_character, getmaxx( w_msg ) - 2, c_white, inv );
    for( const std::string &line : tools ) {
        msg += line + "\n";
    }

    return ok;
}

shared_ptr_fast<ui_adaptor> veh_interact::create_or_get_ui_adaptor( map &here )
{
    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if( !current_ui ) {
        ui = current_ui = make_shared_fast<ui_adaptor>();
        current_ui->on_screen_resize( [this]( ui_adaptor & current_ui ) {
            if( ui_hidden ) {
                current_ui.position( point::zero, point::zero );
                return;
            }
            allocate_windows();
            current_ui.position_from_window( catacurses::stdscr );
        } );
        current_ui->mark_resize();
        current_ui->on_redraw( [&here, this]( const ui_adaptor & ) {
            if( ui_hidden ) {
                return;
            }
            display_grid();
            display_name();
            display_stats( here );
            display_veh( here );

            werase( w_parts );
            vehicle_ui::print_part_list( *veh, w_parts, 0, getmaxy( w_parts ) - 1, getmaxx( w_parts ), cpart,
                                         highlight_part, true, false );
            wnoutrefresh( w_parts );

            werase( w_msg );
            if( !msg.has_value() ) {
                vehicle_ui::print_vparts_descs( *veh, w_msg, getmaxy( w_msg ), getmaxx( w_msg ), cpart, start_at,
                                                start_limit );
            } else {
                draw_scrolled_msg( w_msg, msg.value(), w_msg_scroll_offset );
            }
            wnoutrefresh( w_msg );

            if( install_info ) {
                display_list( install_info->pos, install_info->tab_vparts, 2 );
                display_details( sel_vpart_info );
            } else if( remove_info ) {
                display_details( sel_vpart_info );
                display_overview( here );
            } else {
                display_overview( here );
            }
            display_mode( here );
        } );
    }
    return current_ui;
}

void veh_interact::hide_ui( map &here, const bool hide )
{
    if( hide != ui_hidden ) {
        ui_hidden = hide;
        create_or_get_ui_adaptor( here )->mark_resize();
    }
}

void veh_interact::do_main_loop( map &here )
{
    input_context::scoped_activation active_context( main_context );
    bool finish = false;
    Character &player_character = get_player_character();
    const bool owned_by_player = cata_mp::is_client_mode() ?
                                 !veh->has_owner() || veh->is_owned_by( player_character ) :
                                 veh->handle_potential_theft( player_character, true );
    faction *owner_fac = g->sim_world().faction_manager_ptr->get(
                             veh->has_owner() ? veh->get_owner() : faction_no_faction );
    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    while( !finish ) {
        calc_overview( here );
        ui_manager::redraw();
        const int description_scroll_lines = catacurses::getmaxy( w_parts ) - 4;
        const std::string action = main_context.handle_input();
        msg.reset();
        if( handle_preview_input( here, action ) ) {
            continue;
        }
        if( action == "QUIT" ) {
            finish = true;
        } else if( action == "INSTALL" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                do_install( here );
            }
        } else if( action == "REPAIR" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                do_repair( here );
            }
        } else if( action == "MEND" ) {
            if( veh->handle_potential_theft( player_character ) ) {
                do_mend( here );
            }
        } else if( action == "REFILL" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                do_refill( here );
            }
        } else if( action == "REMOVE" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                do_remove( here );
            }
        } else if( action == "RENAME" ) {
            if( owned_by_player ) {
                do_rename();
            } else if( owner_fac ) {
                popup( _( "You cannot rename this vehicle as it is owned by: %s." ), owner_fac->get_name() );
            }
        } else if( action == "SIPHON" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                do_siphon( here );
                finish = !player_character.mind().activity.is_null();
                if( !finish ) {
                    cache_tool_availability();
                    move_cursor( here, point_rel_ms::zero );
                }
            }
        } else if( action == "UNLOAD" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                finish = ccb::legacy_frontends::menus::run_with_interactive_choices(
                g->runtime(), [&]() {
                    return do_unload( here );
                } );
            }
        } else if( action == "CHANGE_SHAPE" ) {
            sel_cmd = VEHICLE_SHAPE;
        } else if( action == "ASSIGN_CREW" ) {
            if( owned_by_player ) {
                do_assign_crew( here );
            } else if( owner_fac ) {
                popup( _( "You cannot assign crew on this vehicle as it is owned by: %s." ),
                       owner_fac->get_name() );
            }
        } else if( action == "RELABEL" ) {
            if( owned_by_player ) {
                do_relabel( here );
            } else if( owner_fac ) {
                popup( _( "You cannot relabel this vehicle as it is owned by: %s." ), owner_fac->get_name() );
            }
        } else {
            handle_main_loop_scroll_or_nav(
                here, action, description_scroll_lines,
            [this]( map & m, int dz ) {
                change_deck( m, dz );
            },
            [this]( map & m, const point_rel_ms & d, int ds ) {
                move_cursor( m, d, ds );
            },
            [this]( map & m, int df ) {
                move_fuel_cursor( m, df );
            },
            [this]( int dy ) {
                move_overview_line( dy );
            } );
        }
        if( sel_cmd != VEHICLE_QUIT || ( cata_mp::is_client_mode() && player_character.mind().activity ) ) {
            finish = true;
        }
    }
}

void veh_interact::add_overview_fuel_store( vehicle_part &pt, bool selectable,
        const input_event &hotkey )
{
    if( pt.is_tank() ) {
        overview_opts.emplace_back(
            "2_TANK", &pt, selectable, hotkey,
            ccb::legacy_frontends::menus::veh_interact_detail::print_tank_details );
        return;
    }
    if( pt.is_fuel_store() ) {
        if( !( pt.is_turret() || pt.is_battery() || pt.is_reactor() ) ) {
            auto no_tank_details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                // An empty fuel store can still report its default ammo type.
                // Solid fuel is in a magazine pocket, not a container pocket.
                if( pt.ammo_remaining() > 0 && !pt.ammo_current().is_null() ) {
                    const itype *pt_ammo_cur = item::find_type( pt.ammo_current() );
                    const double vol_L = units::to_liter( ccb::domains::items::first_ammo( pt.base ).volume() );
                    int offset = 1;
                    std::string fmtstring = "%s  %5.1fL";
                    if( pt.is_leaking() ) {
                        fmtstring = str_cat( "%s  ", leak_marker, "%5.1fL", leak_marker );
                        offset = 0;
                    }
                    right_print( w, y, offset, pt_ammo_cur->color,
                                 string_format( fmtstring, item::nname( pt.ammo_current() ),
                                                round_up( vol_L, 1 ) ) );
                }
            };
            overview_opts.emplace_back( "2_TANK", &pt, selectable, hotkey, no_tank_details );
        }
    }
}
