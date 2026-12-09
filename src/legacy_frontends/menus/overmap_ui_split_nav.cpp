#include "legacy_frontends/menus/overmap_ui_split_helpers.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/travel_activity.h"
#include "avatar.h"
#include "domains/character/char_movement_ops.h"
#include "domains/creatures/mongroup.h"
#include "domains/map/coordinate_conversions.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "legacy_frontends/output_ui.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/mapgen_parameter.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/worldgen/overmap_ui.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"

#ifdef TILES
    #include "domains/systems/cached_options.h"
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

namespace
{
const flag_id json_flag_LEVITATION( "LEVITATION" );
} // namespace

namespace overmap_ui
{
void set_special_args( tripoint_abs_omt &curs )
{
    std::optional<mapgen_arguments> *maybe_args = overmap_buffer.mapgen_args( curs );
    if( !maybe_args ) {
        popup( _( "No overmap special args at this location." ) );
        return;
    }
    if( *maybe_args ) {
        popup( _( "Overmap special args at this location have already been set." ) );
        return;
    }
    std::optional<overmap_special_id> s = overmap_buffer.overmap_special_at( curs );
    if( !s ) {
        popup( _( "No overmap special at this location from which to fetch parameters." ) );
        return;
    }
    const overmap_special &special = **s;
    const mapgen_parameters &params = special.get_params();
    mapgen_arguments args;
    for( const std::pair<const std::string, mapgen_parameter> &p : params.map ) {
        const std::string param_name = p.first;
        const mapgen_parameter &param = p.second;
        std::vector<std::string> possible_values = param.all_possible_values( params );
        uilist arg_menu;
        arg_menu.title = string_format( _( "Select value for mapgen argument %s: " ), param_name );
        for( size_t i = 0; i != possible_values.size(); ++i ) {
            arg_menu.addentry( i, true, 0, possible_values[i] );
        }
        arg_menu.query();
        if( arg_menu.ret < 0 ) {
            return;
        }
        args.map[param_name] = cata_variant::from_string(
                                   param.type(), std::move( possible_values[arg_menu.ret] ) );
    }
    *maybe_args = args;
}

void modify_horde_func( tripoint_abs_omt &curs )
{
    overmap &map_at_cursor = overmap_buffer.get( project_to<coords::om>( curs ).xy() );
    std::vector<std::reference_wrapper<mongroup>> hordes =
        map_at_cursor.debug_unsafe_get_groups_at( curs );
    if( hordes.empty() ) {
        if( query_yn( _( "No hordes there.  Would you like to make a new horde?" ) ) ) {
            debug_menu::wishmonstergroup( curs );
        }
        return;
    }
    uilist horde_list;
    int entry_num = 0;
    for( auto &horde_wrapper : hordes ) {
        mongroup &mg = horde_wrapper.get();
        const int displayed_monster_num = mg.monsters.empty() ? mg.population : mg.monsters.size();
        horde_list.addentry( entry_num, true, -1,
                             string_format( _( "group(type: %s) with %d monsters" ),
                                            mg.type.c_str(), displayed_monster_num ) );
    }
    horde_list.query();
    const int selected_group = horde_list.ret;
    if( selected_group < 0 || static_cast<size_t>( selected_group ) > hordes.size() ) {
        return;
    }
    mongroup &chosen_group = hordes[selected_group];

    uilist smenu;
    smenu.addentry( 0, true, 'I', _( "Set horde's interest (in %%)" ) );
    smenu.addentry( 1, true, 'D', _( "Set horde's destination" ) );
    smenu.addentry( 2, true, 'P', _( "Modify horde's population" ) );
    smenu.addentry( 3, true, 'M', _( "Add a new monster to the horde" ) );
    smenu.addentry( 4, true, 'B', _( "Set horde behavior" ) );
    smenu.addentry( 5, true, 'T', _( "Set horde's boolean values" ) );
    smenu.addentry( 6, true, 'A', _( "Add another horde to this location" ) );
    smenu.query();
    int new_value = 0;
    tripoint_abs_omt horde_destination = tripoint_abs_omt::zero;
    switch( smenu.ret ) {
        case 0:
            new_value = chosen_group.interest;
            if( query_int( new_value, true, _( "Set interest to what value?" ) ) ) {
                chosen_group.set_interest( new_value );
            }
            break;
        case 1:
            horde_destination = ui::omap::choose_point(
                                    _( "Select a target destination for the horde." ), true );
            if( !horde_destination.is_invalid() && horde_destination != tripoint_abs_omt::zero ) {
                chosen_group.target = project_to<coords::sm>( horde_destination ).xy();
            }
            break;
        case 2:
            new_value = chosen_group.population;
            if( query_int( new_value, true, _( "Set population to what value?" ) ) ) {
                chosen_group.population = new_value;
            }
            break;
        case 3:
            debug_menu::wishmonstergroup_mon_selection( chosen_group );
            break;
        case 4:
            new_value = static_cast<int>( chosen_group.behaviour );
            query_int( new_value, true,
                       _( "Set behavior to which enum value?\nAccepted values:\n0 = none,\n1 = city,\n2=roam,\n3=nemesis" ) );
            chosen_group.behaviour = static_cast<mongroup::horde_behaviour>( new_value );
            break;
        case 5:
            chosen_group.horde = query_yn(
                                     _( "Set group's \"horde\" value to true?  (Select no to set to false)  \nCurrently %s" ),
                                     chosen_group.horde ? _( "true" ) : _( "false" ) );
            chosen_group.dying = query_yn(
                                     _( "Set group's \"dying\" value to true?  (Select no to set to false)  \nCurrently %s" ),
                                     chosen_group.dying ? _( "true" ) : _( "false" ) );
            break;
        case 6:
            debug_menu::wishmonstergroup( curs );
            break;
        default:
            break;
    }
}

std::vector<tripoint_abs_omt> get_overmap_path_to( const tripoint_abs_omt &dest,
        bool driving, bool direct_travel )
{
    if( overmap_buffer.seen( dest ) == om_vision_level::unseen ) {
        return {};
    }
    const Character &player_character = get_player_character();
    map &here = get_map();
    const tripoint_abs_omt player_omt_pos = player_character.pos_abs_omt();
    overmap_path_params params;
    vehicle *player_veh = nullptr;
    if( driving ) {
        const optional_vpart_position vp = here.veh_at( player_character.pos_bub() );
        if( !vp.has_value() ) {
            debugmsg( "Failed to find driven vehicle" );
            return {};
        }
        player_veh = &vp->vehicle();
        const bool can_fly = ccb::domains::vehicles::kinematics::is_aircraft( *player_veh, here ) &&
                             player_veh->is_flying_in_air();
        const bool can_float = player_veh->can_float( here );
        const bool can_drive = ccb::domains::vehicles::kinematics::valid_wheel_config(
                                   *player_veh, here );
        if( can_fly ) {
            params = overmap_path_params::for_aircraft();
        } else if( can_float && !can_drive ) {
            params = overmap_path_params::for_watercraft();
        } else if( can_drive ) {
            const float offroad_coeff = ccb::domains::vehicles::kinematics::k_traction(
                                            *player_veh, here,
                                            ccb::domains::vehicles::kinematics::wheel_area( *player_veh ) *
                                            ccb::domains::vehicles::kinematics::average_offroad_rating( *player_veh ) );
            params = overmap_path_params::for_land_vehicle(
                         offroad_coeff, player_veh->get_points().size() <= 3, can_float );
        } else {
            return {};
        }
    } else {
        params = overmap_path_params::for_player();
        const oter_id dest_ter = overmap_buffer.ter_existing( dest );
        if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, player_character.pos_bub() ) ||
            is_water_body( dest_ter ) ) {
            params.set_cost( oter_travel_cost_type::water, 100 );
        }
        if( player_character.has_flag( json_flag_LEVITATION ) ) {
            params.set_cost( oter_travel_cost_type::air, 8 );
        }
    }

    if( direct_travel ) {
        params = overmap_path_params::flatten_pathfinding_costs( params );
    }
    const tripoint_abs_omt start_omt_pos = driving ? player_veh->pos_abs_omt() : player_omt_pos;
    if( dest == player_omt_pos || dest == start_omt_pos ) {
        return {};
    }
    return overmap_buffer.get_travel_path( start_omt_pos, dest, params ).points;
}

void show_north_america_chart( point_abs_omt center, bool reveal_all )
{
    input_context controls( "OVERMAP" );
    for( const char *act : {
             "zoom_in", "zoom_out", "CENTER", "NORTH_AMERICA_ATLAS", "QUIT", "HELP_KEYBINDINGS"
         } ) {
        controls.register_action( act );
    }
    controls.register_directions();

    const point_abs_omt start = center;
    int stride = 512;
    catacurses::window chart;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & adaptor ) {
        chart = catacurses::newwin( TERMY, TERMX, point::zero );
        adaptor.position_from_window( chart );
    } );
    ui.mark_resize();

    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( chart );
        const int width = getmaxx( chart );
        const int height = getmaxy( chart ) - 3;
        if( width < 1 || height < 1 ) {
            wnoutrefresh( chart );
            return;
        }
        const point cursor( width / 2, height / 2 );
        const point_abs_omt origin = center - cursor * stride;
        const auto water = north_america::raster( origin, width, height, stride, true );
        const auto roads = north_america::chart_roads( origin, width, height, stride );
        const auto known = [&]( std::string_view jurisdiction ) {
            return reveal_all || ( !jurisdiction.empty() &&
                                   get_avatar().maybe_get_value( north_america::chart_discovery_key( jurisdiction ) ) );
        };

        mvwprintz( chart, point::zero, c_white, _( "North America atlas" ) );
        for( int y = 0; y < height; ++y ) {
            for( int x = 0; x < width; ++x ) {
                const std::size_t index = y * width + x;
                const point_abs_omt position = origin + point( x, y ) * stride;
                const auto type = water[index];
                const bool detail = known( north_america::jurisdiction_at(
                                               project_to<coords::ms>( position ) ) );
                char glyph = type != north_america::terrain::ocean ? '.' : ' ';
                nc_color color = c_dark_gray;
                if( detail ) {
                    color = c_green;
                    if( type == north_america::terrain::lake || type == north_america::terrain::river ) {
                        glyph = '~';
                        color = c_light_blue;
                    }
                    if( roads[index] ) {
                        glyph = roads[index] >= 4 ? '=' : '-';
                        color = roads[index] >= 4 ? c_yellow : c_light_gray;
                    }
                }
                mvwputch( chart, point( x, y + 1 ), color, glyph );
            }
        }
        std::string city_name;
        for( const north_america::place &place : north_america::cities() ) {
            if( stride >= 512 && place.population < 500000 ) {
                continue;
            }
            const point screen = divide_xy_round_to_minus_infinity(
                                     place.position.raw() - origin.raw(), stride );
            if( screen.x < 0 || screen.y < 0 || screen.x >= width || screen.y >= height ||
                !known( north_america::jurisdiction_at( project_to<coords::ms>( place.position ) ) ) ) {
                continue;
            }
            mvwputch( chart, screen + point( 0, 1 ), c_white, 'o' );
            if( screen == cursor ) {
                city_name = place.name;
            }
        }
        mvwputch( chart, cursor + point( 0, 1 ), c_white, '+' );
        const std::string_view code = north_america::jurisdiction_at( project_to<coords::ms>( center ) );
        const std::string location = city_name.empty() ? std::string( code ) : city_name;
        mvwprintz( chart, point( 0, height + 1 ), c_light_gray, _( "%.1f km/cell  %s" ),
                   stride * SEEX * 2 / 1000.0,
                   known( code ) ? location : _( "Read a regional road map to reveal details." ) );
        mvwprintz( chart, point( 0, height + 2 ), c_light_gray,
                   _( "= Highway  - Road  ~ Water  o City  [%s] Overmap" ),
                   controls.get_desc( "NORTH_AMERICA_ATLAS" ) );
        wnoutrefresh( chart );
    } );

    while( true ) {
        ui.invalidate_ui();
        ui_manager::redraw();
        const std::string action = controls.handle_input();
        if( action == "QUIT" || action == "NORTH_AMERICA_ATLAS" ) {
            return;
        }
        if( const auto direction = controls.get_direction_rel_omt( action ) ) {
            const point next = center.raw() + direction->xy().raw() * stride * 3;
            center = point_abs_omt( std::clamp( next.x, -450000, 450000 ),
                                    std::clamp( next.y, -450000, 450000 ) );
        } else if( action == "zoom_in" ) {
            stride = std::max( 8, stride / 2 );
        } else if( action == "zoom_out" ) {
            stride = std::min( 8192, stride * 2 );
        } else if( action == "CENTER" ) {
            center = start;
        }
    }
}

bool try_travel_to_destination( avatar &player_character, const tripoint_abs_omt &curs,
                                const tripoint_abs_omt &dest, const bool driving )
{
    std::vector<tripoint_abs_omt> path = player_character.mind().omt_path;
    if( path.empty() || std::find( path.begin(), path.end(), dest ) == path.end() ) {
        path = get_overmap_path_to( dest, driving );
    }
    if( path.empty() ) {
        const std::string popupmsg = dest.z() == player_character.posz()
                                     ? _( "Unable to find a path from the current location:" )
                                     : _( "Auto travel requires source and destination on same Z level:" );
        const std::string ok = _( "OK" );
        string_input_popup().title( popupmsg ).width( ok.length() ).text( ok ).only_digits( false ).query();
        return false;
    }

    const bool dest_is_curs = curs == dest;
    bool path_changed = false;
    if( path.front() == player_character.mind().omt_path.front() &&
        path != player_character.mind().omt_path ) {
        path_changed = true;
        player_character.mind().omt_path.swap( path );
        ui_manager::redraw();
    }
    std::string confirm_msg;
    if( !driving && player_character.weight_carried() > player_character.weight_capacity() ) {
        confirm_msg = _( "You are overburdened, are you sure you want to travel (it may be painful)?" );
    } else if( !driving && player_character.body_state().in_vehicle ) {
        confirm_msg = _( "You are in a vehicle but not driving.  Are you sure you want to walk?" );
    } else if( driving ) {
        confirm_msg = dest_is_curs ? _( "Drive to this point?" ) : _( "Drive to your destination?" );
    } else {
        confirm_msg = dest_is_curs ? _( "Travel to this point?" ) : _( "Travel to your destination?" );
    }
    if( query_yn( confirm_msg ) ) {
        if( !path_changed ) {
            player_character.mind().omt_path.swap( path );
        }
        if( driving ) {
            player_character.assign_activity( autodrive_activity_actor() );
        } else {
            ccb::domains::character::reset_move_mode( player_character );
            player_character.assign_activity( travel_activity_actor() );
        }
        return true;
    }
    if( path_changed ) {
        player_character.mind().omt_path.swap( path );
    }
    return false;
}

bool map_redraw_needed( const std::string &action, const map_view_state &drawn,
                        const map_view_state &now, const bool animated_tiles )
{
    return action != "TIMEOUT" || animated_tiles || drawn.cursor != now.cursor ||
           drawn.show_overlays != now.show_overlays;
}

bool overmap_tiles_animated()
{
#if defined(TILES)
    return use_tiles && use_tiles_overmap && overmap_tilecontext &&
           overmap_tilecontext->has_animated_tiles();
#else
    return false;
#endif
}
} // namespace overmap_ui
