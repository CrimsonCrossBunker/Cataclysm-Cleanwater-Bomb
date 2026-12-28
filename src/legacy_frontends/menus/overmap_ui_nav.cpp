#include "legacy_frontends/menus/overmap_ui_helpers.h"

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

#include "activities/actor_defs_combat_tech.h"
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
#include "domains/worldgen/overmap_travel_path.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/worldgen/overmap_ui.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "domains/creatures/monster.h"

#ifdef TILES
    #include "domains/systems/cached_options.h"
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
    #include "legacy_frontends/sdl/smooth_camera.h"
#endif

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
    return ccb::domains::worldgen::build_overmap_travel_path(
               get_player_character(), dest, driving, direct_travel, /*require_seen_dest=*/true );
}

bool try_travel_to_destination( avatar &player_character, const tripoint_abs_omt &curs,
                                const tripoint_abs_omt &dest, const bool driving )
{
    const tripoint_abs_omt start_omt =
        ccb::domains::worldgen::current_overmap_travel_origin( player_character, driving );
    if( dest == start_omt || ( !driving && dest == player_character.pos_abs_omt() ) ) {
        player_character.mind().omt_path.clear();
        ccb::domains::worldgen::set_overmap_travel_metadata( player_character, false, false );
        ui_manager::redraw();
        popup( _( "You are already at your destination." ) );
        return false;
    }

    const bool direct_travel =
        !player_character.mind().omt_path.empty() &&
        player_character.mind().omt_path.front() == dest &&
        ccb::domains::worldgen::is_overmap_travel_direct( player_character );
    std::vector<tripoint_abs_omt> path = player_character.mind().omt_path;
    const bool reusable_existing_path =
        !path.empty() &&
        path.front() == dest &&
        path.back() == start_omt &&
        ccb::domains::worldgen::is_overmap_travel_driving( player_character ) == driving;
    if( !reusable_existing_path ) {
        path = get_overmap_path_to( dest, driving, direct_travel );
    }
    if( path.empty() ) {
        const std::string popupmsg = dest.z() == start_omt.z()
                                     ? _( "Unable to find a path from the current location:" )
                                     : _( "Auto travel requires source and destination on same Z level:" );
        const std::string ok = _( "OK" );
        string_input_popup().title( popupmsg ).width( ok.length() ).text( ok ).only_digits( false ).query();
        return false;
    }

    const bool dest_is_curs = curs == dest;
    const bool same_dest_replanned =
        !player_character.mind().omt_path.empty() &&
        path.front() == player_character.mind().omt_path.front() &&
        path != player_character.mind().omt_path;
    if( same_dest_replanned ) {
        player_character.mind().omt_path = path;
        ccb::domains::worldgen::set_overmap_travel_metadata(
            player_character, direct_travel, driving );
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
        if( !same_dest_replanned ) {
            player_character.mind().omt_path = std::move( path );
            ccb::domains::worldgen::set_overmap_travel_metadata(
                player_character, direct_travel, driving );
        }
        if( driving ) {
            player_character.assign_activity( autodrive_activity_actor() );
        } else {
            ccb::domains::character::reset_move_mode( player_character );
            player_character.assign_activity( travel_activity_actor() );
        }
        return true;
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
           ( overmap_tilecontext->has_animated_tiles() || smooth_overmap_camera_active() );
#else
    return false;
#endif
}
} // namespace overmap_ui
