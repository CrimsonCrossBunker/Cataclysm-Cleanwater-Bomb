#include "domains/worldgen/overmap.h" // IWYU pragma: associated

#include <algorithm>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/character_components.h"
#include "domains/game/world_ops.h"
#include "domains/creatures/horde_map.h"
#include "domains/map/line.h"
#include "domains/systems/localized_comparator.h"
#include "domains/map/map_iterator.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

namespace
{

const oter_str_id oter_forest_disp( "forest" );
const oter_str_id oter_unexplored_disp( "unexplored" );
const oter_type_str_id oter_type_forest_trail_disp( "forest_trail" );
const trait_id trait_DEBUG_CLAIRVOYANCE_disp( "DEBUG_CLAIRVOYANCE" );

bool get_scent_glyph( const ccb::sim::WorldRuntime &rt, const tripoint_abs_omt &pos,
                      nc_color &ter_color, std::string &ter_sym )
{
    if( rt.overmaps() == nullptr ) {
        return false;
    }
    scent_trace possible_scent = rt.overmaps()->scent_at( pos );
    if( possible_scent.creation_time != calendar::before_time_starts ) {
        color_manager &color_list = get_all_colors();
        int i = 0;
        time_duration scent_age = calendar::now( rt ) - possible_scent.creation_time;
        while( i < num_colors && scent_age > 0_turns ) {
            i++;
            scent_age /= 10;
        }
        ter_color = color_list.get( static_cast<color_id>( i ) );
        int scent_strength = possible_scent.initial_strength;
        char c = '0';
        while( c <= '9' && scent_strength > 0 ) {
            c++;
            scent_strength /= 10;
        }
        ter_sym = std::string( 1, c );
        return true;
    }
    return false;
}

std::pair<std::string, nc_color> oter_horde_symbol_and_color( const int horde_size )
{
    if( horde_size < 5 ) {
        return { "z", c_light_green };
    } else if( horde_size < 13 ) {
        return { "Z", c_light_green };
    } else if( horde_size < 27 ) {
        return { "z", c_green };
    } else if( horde_size < 47 ) {
        return { "Z", c_green };
    } else if( horde_size < 73 ) {
        return { "z", c_yellow };
    } else if( horde_size < 106 ) {
        return { "Z", c_yellow };
    } else if( horde_size < 147 ) {
        return { "z", c_light_red };
    } else if( horde_size < 195 ) {
        return { "Z", c_light_red };
    } else if( horde_size < 251 ) {
        return { "z", c_red };
    }
    return { "Z", c_red };
}

} // namespace

namespace overmap_ui
{

// {note symbol, note color, offset to text}
std::tuple<char, nc_color, size_t> get_note_display_info( std::string_view note )
{
    std::tuple<char, nc_color, size_t> result {'N', c_yellow, 0};
    bool set_color  = false;
    bool set_symbol = false;

    size_t pos = 0;
    for( int i = 0; i < 2; ++i ) {
        pos = note.find_first_not_of( " :;", pos, 3 );
        if( pos == std::string::npos ) {
            return result;
        }

        const size_t end = note.find_first_of( " :;", pos, 3 );
        if( end == std::string::npos ) {
            return result;
        }

        if( !set_symbol && note[end] == ':' ) {
            std::get<0>( result ) = note[end - 1];
            std::get<2>( result ) = end + 1;
            set_symbol = true;
        } else if( !set_color && note[end] == ';' ) {
            std::get<1>( result ) = get_note_color( note.substr( pos, end - pos ) );
            std::get<2>( result ) = end + 1;
            set_color = true;
        }

        pos = end + 1;
    }

    return result;
}

weather_type_id get_weather_at_point( ccb::sim::WorldRuntime *const rt,
                                       const tripoint_abs_omt &pos )
{
    if( rt == nullptr || rt->overmaps() == nullptr ) {
        return WEATHER_NULL;
    }
    const time_point now = calendar::now( rt );
    const tripoint_abs_ms abs_ms_pos = project_to<coords::ms>( pos );
    const weather_generator_id &wgen = rt->overmaps()->get_settings( pos ).weather;
    return wgen->get_weather_conditions( rt, abs_ms_pos, now,
                                         ccb::domains::game::get_seed( *rt ) );
}

bool get_and_assign_los( int &los, Character &player_character, const tripoint_abs_omt &omp,
                         const int &sight_points )
{
    if( los == -1 ) {
        los = ccb::domains::character::overmap_los( player_character, omp, sight_points );
    }
    return los;
}

} // namespace overmap_ui

oter_vision::blended_omt oter_vision::get_blended_omt_info( overmapbuffer &omb,
        const tripoint_abs_omt &omp, om_vision_level vision )
{
    std::vector<std::pair<oter_id, om_vision_level>> neighbors;
    const auto add_to_neighbors = [&omb, &vision, &neighbors, &omp]( const tripoint_abs_omt & next ) {
        if( next == omp ) {
            return;
        }
        om_vision_level local_vision = omb.seen( next );
        if( local_vision == om_vision_level::unseen ) {
            return;
        }
        oter_id ter = omb.ter( next );
        if( ter->blends_adjacent( vision ) ) {
            return;
        }
        neighbors.emplace_back( ter, vision );
    };
    for( const tripoint_abs_omt &next : tripoint_range<tripoint_abs_omt>( omp + point::north_west,
            omp + point::south_east ) ) {
        add_to_neighbors( next );
    }
    if( neighbors.empty() ) {
        for( const tripoint_abs_omt &next : tripoint_range<tripoint_abs_omt>( omp + point( -2, -2 ),
                omp + point( 2, 2 ) ) ) {
            add_to_neighbors( next );
        }
    }
    if( neighbors.empty() ) {
        oter_vision::blended_omt ret;
        ret.id = oter_unexplored_disp;
        ret.sym = oter_unexplored_disp->get_symbol( om_vision_level::full );
        ret.color = oter_unexplored_disp->get_color( om_vision_level::full );
        ret.name = oter_unexplored_disp->get_name( om_vision_level::full );
        return ret;
    }
    std::vector<std::pair<size_t, int>> counts;
    for( size_t i = 0; i < neighbors.size(); ++i ) {
        const auto refers_to_same = [i, &neighbors]( const std::pair<size_t, int> &entry ) {
            return neighbors[entry.first] == neighbors[i];
        };
        auto it = std::find_if( counts.begin(), counts.end(), refers_to_same );
        if( it == counts.end() ) {
            counts.emplace_back( i, 1 );
            continue;
        }
        it->second += 1;
    }
    const auto sort_counts = [&neighbors]( const std::pair<size_t, int> &l,
    const std::pair<size_t, int> &r ) {
        if( l.second != r.second ) {
            return l.second > r.second;
        }
        const std::pair<oter_id, om_vision_level> left = neighbors[l.first];
        const std::pair<oter_id, om_vision_level> right = neighbors[r.first];
        return localized_compare( left.first->get_name( left.second ),
                                  right.first->get_name( right.second ) );
    };
    std::sort( counts.begin(), counts.end(), sort_counts );
    oter_vision::blended_omt ret;
    size_t idx = counts[0].first;
    ret.id = neighbors[idx].first;
    ret.sym = ret.id->get_symbol( neighbors[idx].second );
    ret.color = ret.id->get_color( neighbors[idx].second );
    ret.name = ret.id->get_name( neighbors[idx].second );
    return ret;
}

std::pair<std::string, nc_color> oter_display_lru::get_symbol_and_color( const oter_id &cur_ter,
        om_vision_level vision, const bool show_land_use_codes )
{
    std::pair<std::string, nc_color> ret = {"?", c_red};
    oter_t const *info = nullptr;
    for( const auto &c : cache ) {
        if( c.first == cur_ter ) {
            info = c.second;
            break;
        }
    }
    if( !info ) {
        info = &cur_ter.obj();
        cache[cache_next] = std::make_pair( cur_ter, info );
        cache_next = ( cache_next + 1 ) % cache_size;
    }
    if( info ) {
        ret.second = info->get_color( vision, show_land_use_codes );
        ret.first = info->get_symbol( vision, show_land_use_codes );
    }
    return ret;
}

std::pair<std::string, nc_color> oter_symbol_and_color( ccb::sim::WorldRuntime &rt,
        const tripoint_abs_omt &omp, oter_display_args &args, const oter_display_options &opts,
        oter_display_lru *lru )
{
    std::pair<std::string, nc_color> ret;
    overmapbuffer &omb = *rt.overmaps();

    oter_id cur_ter = oter_str_id::NULL_ID();
    Character &player_character = rt.u();
    std::vector<point_abs_omt> plist;
    const bool blink = opts.blink || ccb::domains::game::overmap_only_auto_travel( rt );

    if( blink && !opts.mission_inbounds && opts.mission_target ) {
        plist = line_to( opts.center.xy(), opts.mission_target->xy() );
    }

    if( args.vision != om_vision_level::unseen ) {
        cur_ter = omb.ter( omp );
    }

    const bool debug_horde = rt.overmap_ui().overmap_debug_mongroup ||
                             player_character.has_trait( trait_DEBUG_CLAIRVOYANCE_disp );
    const bool can_see_horde = overmap_ui::get_and_assign_los( args.los, player_character, omp,
        opts.sight_points ) || debug_horde ;
    const bool show_hordes = blink && opts.showhordes && can_see_horde;
    const int horde_size = show_hordes ? omb.get_horde_size( omp,
        horde_map_flavors::active | horde_map_flavors::idle ) : 0;

    if( blink && opts.show_pc && !opts.hilite_pc && omp == player_character.pos_abs_omt() ) {
        ret.second = player_character.symbol_color();
        ret.first = "@";
    } else if( opts.show_weather && ( rt.overmap_ui().overmap_debug_weather ||
                                      overmap_ui::get_and_assign_los( args.los_sky, player_character, omp, opts.sight_points * 2 ) ) ) {
        const weather_type_id type = overmap_ui::get_weather_at_point( &rt, omp );
        ret.second = type->map_color;
        ret.first = type->get_symbol();
    } else if( opts.debug_scent && get_scent_glyph( rt, omp, ret.second, ret.first ) ) {
        // get_scent_glyph has changed ret.second and ret.first if omp has a scent
    } else if( blink &&
               ccb::domains::game::overmap_distance_limit_line( rt, omp ) ) {
        ret.second = c_light_red;
        ret.first = "X";
    } else if( blink && omb.is_marked_dangerous( omp ) ) {
        ret.second = c_red;
        ret.first = "X";
    } else if( ( blink || opts.hilite_mission ) && opts.mission_inbounds && opts.mission_target &&
               ( !opts.hilite_mission || omp.z() != opts.mission_target->z() ) &&
               omp.xy() == opts.mission_target->xy() ) {
        ret.second = c_red;
        ret.first = "*";
        if( opts.mission_target->z() > opts.center.z() ) {
            ret.first = "^";
        } else if( opts.mission_target->z() < opts.center.z() ) {
            ret.first = "v";
        }
    } else if( !opts.mission_inbounds && !opts.drawn_mission && args.edge_tile &&
               std::find( plist.begin(), plist.end(), omp.xy() ) != plist.end() ) {
        ret.first = "*";
        ret.second = c_red;
        opts.drawn_mission = true;
    } else if( blink && rt.overmap_ui().overmap_show_map_notes && omb.has_note( omp ) ) {
        std::tie( ret.first, ret.second,
                  std::ignore ) = overmap_ui::get_note_display_info( omb.note( omp ) );
    } else if( args.vision == om_vision_level::unseen ) {
        ret.second = oter_unexplored_disp.obj().get_color( om_vision_level::full );
        ret.first = oter_unexplored_disp.obj().get_symbol( om_vision_level::full );
    } else if( blink && opts.npc_color.count( omp ) != 0 ) {
        ret.second = opts.npc_color.at( omp ).color;
        ret.first = "@";
    } else if( blink && opts.player_path_route.find( omp.xy() ) != opts.player_path_route.end() ) {
        ret.second = c_blue;
        const int player_path_z = opts.player_path_route.at( omp.xy() );
        ret.first = player_path_z == omp.z() ? "!" : ( player_path_z > omp.z() ? "^" : "v" );
    } else if( blink && opts.npc_path_route.find( omp ) != opts.npc_path_route.end() ) {
        ret.second = c_red;
        ret.first = "!";
    } else if( blink && opts.show_map_revealed &&
               player_character.progression().map_revealed_omts.find( omp ) != player_character.progression().map_revealed_omts.end() ) {
        ret.second = c_magenta;
        ret.first = "&";
    } else if( horde_size >= HORDE_VISIBILITY_SIZE ) {
        ret = oter_horde_symbol_and_color( horde_size );
    } else if( blink && omb.has_vehicle( omp ) ) {
        ret.second = c_cyan;
        ret.first = omb.get_vehicle_ter_sym( omp );
    } else if( !opts.sZoneName.empty() && opts.tripointZone.xy() == omp.xy() ) {
        ret.second = c_yellow;
        ret.first = "Z";
    } else if( cur_ter->blends_adjacent( args.vision ) ) {
        oter_vision::blended_omt here = oter_vision::get_blended_omt_info( omb, omp, args.vision );
        ret.first = here.sym;
        ret.second = here.color;
    } else if( !rt.overmap_ui().overmap_show_forest_trails && cur_ter &&
               ( cur_ter->get_type_id() == oter_type_forest_trail_disp ) ) {
        ret = lru ? lru->get_symbol_and_color( oter_forest_disp.id(),
        args.vision, rt.overmap_ui().overmap_show_land_use_codes ) : std::pair<std::string, nc_color> {
            oter_forest_disp->get_symbol( args.vision, rt.overmap_ui().overmap_show_land_use_codes ),
            oter_forest_disp->get_color( args.vision, rt.overmap_ui().overmap_show_land_use_codes )
        };
        if( opts.show_explored && omb.is_explored( omp ) ) {
            ret.second = c_dark_gray;
        }
    } else {
        ret = lru ? lru->get_symbol_and_color( cur_ter, args.vision,
                                               rt.overmap_ui().overmap_show_land_use_codes ) : std::pair<std::string, nc_color> {
            cur_ter->get_symbol( args.vision, rt.overmap_ui().overmap_show_land_use_codes ),
            cur_ter->get_color( args.vision, rt.overmap_ui().overmap_show_land_use_codes )
        };
        if( opts.show_explored && omb.is_explored( omp ) ) {
            ret.second = c_dark_gray;
        }
    }

    if( opts.hilite_mission && opts.mission_target && *opts.mission_target == omp ) {
        ret.second = red_background( ret.second );
    }
    if( opts.hilite_pc && opts.show_pc && opts.center.xy() == omp.xy() ) {
        ret.second = hilite( ret.second );
    }

    return ret;
}
