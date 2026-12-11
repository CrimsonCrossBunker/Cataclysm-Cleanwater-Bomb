#include "legacy_frontends/menus/game_tile_info_ui.h"

#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/pimpl.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/game/sim_world.h"
#include "domains/map/drawing_primitives.h"
#include "domains/map/map.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/point.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/menus/live_view.h"
#include "legacy_frontends/menus/vehicle_ui.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

namespace
{
struct subtile_tile_info_target {
    const vehicle *info_veh = nullptr;
    int info_part = -1;
    std::optional<point> info_mount;
    bool exact_sub_slot = false;
};

subtile_tile_info_target resolve_subtile_tile_info_target( const map &here,
        const tripoint_bub_ms &lp, const optional_vpart_position &vp,
        const std::optional<point> &subtile )
{
    subtile_tile_info_target target;
    target.info_veh = veh_pointer_or_null( vp );
    target.info_part = vp ? vp->part_index() : -1;
    if( !subtile ) {
        return target;
    }
    const vehicle *sub_veh = ( target.info_veh && target.info_veh->is_subtile() )
                             ? target.info_veh : nullptr;
    std::vector<int> sub_hits;
    if( sub_veh ) {
        sub_hits = sub_veh->parts_at_subtile_world( here, lp, *subtile );
    } else {
        for( const tripoint_bub_ms &near_p : here.points_in_radius( lp, 1 ) ) {
            if( near_p.z() != lp.z() ) {
                continue;
            }
            const optional_vpart_position nvp = here.veh_at( near_p );
            if( nvp && nvp->vehicle().is_subtile() ) {
                std::vector<int> cand = nvp->vehicle().parts_at_subtile_world( here, lp, *subtile );
                if( !cand.empty() ) {
                    sub_veh = &nvp->vehicle();
                    sub_hits = std::move( cand );
                    break;
                }
            }
        }
    }
    if( sub_veh != nullptr ) {
        target.info_veh = sub_veh;
        target.info_part = sub_hits.empty() ? -1 : sub_hits.front();
        target.info_mount = sub_veh->world_subtile_to_mount( here, lp, *subtile ).raw();
        target.exact_sub_slot = true;
    }
    return target;
}

void print_unseen_tile_special_vision( game &g_inst, const Creature *creature,
                                       const catacurses::window &w_look, int &line )
{
    static std::string raw_description;
    static std::string parsed_description;
    if( creature == nullptr ) {
        raw_description.clear();
        return;
    }
    const_dialogue d( get_const_talker_for( g_inst.sim_world().u ),
                      get_const_talker_for( *creature ) );
    const enchant_cache::special_vision sees_with_special =
        g_inst.sim_world().u.enchantment_cache->get_vision( d );
    if( !sees_with_special.is_empty() ) {
        if( raw_description.empty() ) {
            const enchant_cache::special_vision_descriptions special_vis_desc =
                g_inst.sim_world().u.enchantment_cache->get_vision_description_struct(
                    sees_with_special, d );
            raw_description = special_vis_desc.description.translated();
            parse_tags( raw_description, *g_inst.sim_world().u.as_character(), *creature );
            parsed_description = raw_description;
        }
        mvwprintw( w_look, point( 1, ++line ), parsed_description );
    }
}
} // namespace

void game_tile_info_ui::print_all_tile_info(
    game &g_inst, const tripoint_bub_ms &lp, const catacurses::window &w_look,
    const std::string_view area_name, int column, int &line, const int last_line,
    const visibility_variables &cache, const std::optional<point> subtile )
{
    map &here = get_map();

    visibility_type visibility = visibility_type::HIDDEN;
    const bool inbounds = here.inbounds( lp );
    if( inbounds ) {
        visibility = ccb::domains::maps::get_visibility(
                         here, ccb::domains::maps::apparent_light_at( here, lp, cache ), cache );
    }
    const Creature *creature = get_creature_tracker().creature_at( lp, true );
    if( visibility == visibility_type::CLEAR ) {
        const optional_vpart_position vp = here.veh_at( lp );
        const subtile_tile_info_target veh_target =
            resolve_subtile_tile_info_target( here, lp, vp, subtile );
        print_terrain_info( g_inst, lp, w_look, area_name, column, line, true );
        print_fields_info( g_inst, lp, w_look, column, line );
        print_trap_info( g_inst, lp, w_look, column, line );
        print_part_con_info( lp, w_look, column, line );
        print_creature_info( g_inst, creature, w_look, column, line, last_line );
        print_vehicle_info( veh_target.info_veh, veh_target.info_part, w_look, column, line,
                            last_line, veh_target.info_mount, veh_target.exact_sub_slot );
        print_items_info( g_inst, lp, w_look, column, line, last_line );
        print_graffiti_info( lp, w_look, column, line, last_line );
    } else {
        print_terrain_info( g_inst, lp, w_look, area_name, column, line, false );
        print_visibility_info( w_look, column, line, visibility );
        print_unseen_tile_special_vision( g_inst, creature, w_look, line );
    }
    print_debug_info( lp, w_look, column, line );
    if( !inbounds ) {
        return;
    }
    const int max_width = getmaxx( w_look ) - column - 1;
    std::string this_sound = sounds::sound_at( lp );
    if( !this_sound.empty() ) {
        const int lines = fold_and_print( w_look, point( 1, ++line ), max_width, c_light_gray,
                                          _( "From here you heard %s" ), this_sound );
        line += lines - 1;
    } else {
        tripoint_bub_ms tmp = lp;
        for( tmp.z() = here.min_z(); tmp.z() <= here.max_z(); tmp.z()++ ) {
            if( tmp.z() == lp.z() ) {
                continue;
            }
            std::string zlev_sound = sounds::sound_at( tmp );
            if( !zlev_sound.empty() ) {
                const int lines = fold_and_print( w_look, point( 1, ++line ), max_width, c_light_gray,
                                                  tmp.z() > lp.z() ?
                                                  _( "From above you heard %s" ) : _( "From below you heard %s" ), zlev_sound );
                line += lines - 1;
            }
        }
    }
}

void game_tile_info_ui::print_vehicle_info( const vehicle *veh, int veh_part,
        const catacurses::window &w_look, const int column, int &line, const int last_line,
        const std::optional<point> subtile_mount, const bool exact_subtile_slot )
{
    if( !veh ) {
        return;
    }
    if( veh->is_appliance() ) {
        mvwprintz( w_look, point( column, ++line ), c_light_blue, _( "-----APPLIANCE-----" ) );
    } else {
        mvwprintz( w_look, point( column, ++line ), c_light_blue, _( "-----VEHICLE-----" ) );
    }
    if( subtile_mount ) {
        mvwprintz( w_look, point( column, ++line ), c_white, "%s [1/8 %d,%d]", veh->name,
                   subtile_mount->x, subtile_mount->y );
    } else {
        mvwprintz( w_look, point( column, ++line ), c_white, "%s", veh->name );
    }
    if( exact_subtile_slot && veh_part < 0 ) {
        if( line < last_line ) {
            mvwprintz( w_look, point( column, ++line ), c_dark_gray, _( "(Empty 1/8 slot)" ) );
        }
        return;
    }
    line = vehicle_ui::print_part_list( *veh, w_look, ++line, last_line, getmaxx( w_look ), veh_part,
                                        exact_subtile_slot ? veh_part : -1, false,
                                        true, !exact_subtile_slot );
}

void game_tile_info_ui::pre_print_all_tile_info( game &g_inst, const tripoint_bub_ms &lp,
        const catacurses::window &w_info, int &first_line, const int last_line,
        const visibility_variables &cache, const std::optional<point> subtile )
{
    map &here = get_map();
    tripoint_abs_omt omp( coords::project_to<coords::omt>( here.get_abs( lp ) ) );
    const oter_id &cur_ter_m = overmap_buffer.ter( omp );
    om_vision_level vision = overmap_buffer.seen( omp );
    const std::string area_name = cur_ter_m->get_name( vision );
    print_all_tile_info( g_inst, lp, w_info, area_name, 1, first_line, last_line, cache, subtile );
}

void game::draw_look_around_cursor( const tripoint_bub_ms &lp, const visibility_variables &cache,
                                    const std::optional<point> subtile )
{
    const map &here = get_map();
    if( game_windows( *this ).liveview->is_enabled() ) {
        return;
    }
#if defined( TILES )
    if( is_draw_tiles_mode() ) {
        draw_cursor( lp, subtile );
        return;
    }
#else
    ( void )subtile;
#endif
    const tripoint_bub_ms view_center = sim_world().u.pos_bub() + sim_world().u.mind().view_offset;
    visibility_type visibility = visibility_type::HIDDEN;
    if( here.inbounds( lp ) ) {
        visibility = ccb::domains::maps::get_visibility(
                         here, ccb::domains::maps::apparent_light_at( here, lp, cache ), cache );
    }
    const catacurses::window &w_ter = game_windows( *this ).w_terrain;
    if( visibility == visibility_type::CLEAR ) {
        const Creature *const creature = get_creature_tracker().creature_at( lp, true );
        if( creature != nullptr && sim_world().u.sees( here, *creature ) ) {
            creature_ui::draw( *creature, w_ter, view_center, true );
        } else {
            map_draw_ui::drawsq( here, w_ter, lp,
                                 drawsq_params().highlight( true ).center( view_center ) );
        }
        return;
    }
    std::string visibility_indicator = "#";
    nc_color visibility_indicator_color = c_white;
    switch( visibility ) {
        case visibility_type::BOOMER:
        case visibility_type::BOOMER_DARK:
            visibility_indicator_color = c_pink;
            break;
        case visibility_type::DARK:
            visibility_indicator_color = c_dark_gray;
            break;
        case visibility_type::LIT:
            visibility_indicator_color = c_light_gray;
            break;
        case visibility_type::HIDDEN:
        case visibility_type::CLEAR:
            visibility_indicator = "x";
            break;
    }
    const tripoint_rel_ms screen_pos = point_rel_ms( POSX, POSY ) + lp - view_center;
    mvwputch( w_ter, screen_pos.xy().raw(), visibility_indicator_color, visibility_indicator );
}

namespace ccb::internal::game_split
{

void apply_slope_glyph( const map &here, const tripoint_bub_ms &p, int &sym )
{
    if( sym != '.' || !north_america::elevation_active( here.world() ) ) {
        return;
    }
    const point slope = north_america::surface_slope( here, p );
    if( std::hypot( slope.x, slope.y ) < 12 ) {
        return;
    }
    const int east = std::abs( slope.x );
    const int south = std::abs( slope.y );
    if( east > 2 * south ) {
        sym = slope.x > 0 ? 0x2192 : 0x2190;
    } else if( south > 2 * east ) {
        sym = slope.y > 0 ? 0x2193 : 0x2191;
    } else if( slope.y > 0 ) {
        sym = slope.x > 0 ? 0x2198 : 0x2199;
    } else {
        sym = slope.x > 0 ? 0x2197 : 0x2196;
    }
}

} // namespace ccb::internal::game_split
