#include "legacy_frontends/sdl/overmap_render_snapshot.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/char_movement_ops.h"
#include "domains/creatures/creature_render_view.h"
#include "domains/creatures/horde_entity.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/line.h"
#include "domains/map/map_extras.h"
#include "domains/map/map_world_ops.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/uistate.h"
#include "sim/world/world_runtime.h"

namespace
{

const oter_type_str_id oter_type_forest_trail( "forest_trail" );
const trait_id trait_DEBUG_CLAIRVOYANCE( "DEBUG_CLAIRVOYANCE" );
const trait_id trait_DEBUG_NIGHTVISION( "DEBUG_NIGHTVISION" );

tripoint_abs_omt global_omt_to_draw_position( const tripoint_abs_omt &omp )
{
    return tripoint_abs_omt( omp.xy(), 0 );
}

std::optional<std::pair<tripoint_abs_omt, std::string>> compute_mission_arrow(
            const avatar &you,
            const inclusive_cuboid<tripoint_abs_omt> &overmap_area,
            const tripoint_abs_omt &center )
{
    const tripoint_abs_omt mission_target =
        ccb::domains::character::get_active_mission_target( you );
    if( mission_target == tripoint_abs_omt::invalid ) {
        return std::nullopt;
    }
    if( overmap_area.contains( mission_target ) ) {
        return std::make_pair( mission_target, std::string( "mission_cursor" ) );
    }

    inclusive_rectangle<point_abs_omt> area_flat( overmap_area.p_min.xy(), overmap_area.p_max.xy() );
    if( area_flat.contains( mission_target.xy() ) ) {
        const int area_z = center.z();
        const std::string variant = mission_target.z() > area_z ? "mission_arrow_up" : "mission_arrow_down";
        return std::make_pair( tripoint_abs_omt( mission_target.xy(), area_z ), variant );
    }

    const std::vector<tripoint_abs_omt> traj = line_to( center,
            tripoint_abs_omt( mission_target.xy(), center.z() ) );
    if( traj.empty() ) {
        debugmsg( "Failed to gen overmap mission trajectory %s %s",
                  center.to_string(), mission_target.to_string() );
        return std::nullopt;
    }

    tripoint_abs_omt arr_pos = traj[0];
    for( auto it = traj.rbegin(); it != traj.rend(); ++it ) {
        if( overmap_area.contains( *it ) ) {
            arr_pos = *it;
            break;
        }
    }

    const int north_border_y = ( overmap_area.p_max.y() - overmap_area.p_min.y() ) / 3;
    const int south_border_y = north_border_y * 2;
    const int west_border_x = ( overmap_area.p_max.x() - overmap_area.p_min.x() ) / 3;
    const int east_border_x = west_border_x * 2;

    tripoint_abs_omt north_pmax( overmap_area.p_max );
    north_pmax.y() = overmap_area.p_min.y() + north_border_y;
    tripoint_abs_omt south_pmin( overmap_area.p_min );
    south_pmin.y() += south_border_y;
    tripoint_abs_omt west_pmax( overmap_area.p_max );
    west_pmax.x() = overmap_area.p_min.x() + west_border_x;
    tripoint_abs_omt east_pmin( overmap_area.p_min );
    east_pmin.x() += east_border_x;

    const inclusive_cuboid<tripoint_abs_omt> north_sector( overmap_area.p_min, north_pmax );
    const inclusive_cuboid<tripoint_abs_omt> south_sector( south_pmin, overmap_area.p_max );
    const inclusive_cuboid<tripoint_abs_omt> west_sector( overmap_area.p_min, west_pmax );
    const inclusive_cuboid<tripoint_abs_omt> east_sector( east_pmin, overmap_area.p_max );

    std::string arrow = "mission_arrow_";
    if( north_sector.contains( arr_pos ) ) {
        arrow += 'n';
    } else if( south_sector.contains( arr_pos ) ) {
        arrow += 's';
    }
    if( west_sector.contains( arr_pos ) ) {
        arrow += 'w';
    } else if( east_sector.contains( arr_pos ) ) {
        arrow += 'e';
    }
    return std::make_pair( arr_pos, arrow );
}

std::vector<std::pair<nc_color, std::string>> collect_om_center_notes(
            const tripoint_abs_omt &center_pos, const bool overmap_only_auto_travel,
            const bool viewing_weather, const bool has_debug_vision,
            const std::vector<shared_ptr_fast<npc>> &npcs_near_player )
{
    std::vector<std::pair<nc_color, std::string>> notes_window_text;
    if( overmap_only_auto_travel ) {
        notes_window_text.emplace_back( c_yellow, _( "AUTO TRAVELING" ) );
    }
    if( viewing_weather ) {
        notes_window_text.emplace_back( c_yellow, _( "WEATHER MODE" ) );
    }
    if( uistate.overmap_show_map_notes ) {
        const std::string &note_text = overmap_buffer.note( center_pos );
        if( !note_text.empty() ) {
            const std::tuple<char, nc_color, size_t> note_info = overmap_ui::get_note_display_info(
                        note_text );
            const size_t pos = std::get<2>( note_info );
            if( pos != std::string::npos ) {
                notes_window_text.emplace_back( std::get<1>( note_info ), note_text.substr( pos ) );
            }
            if( overmap_buffer.is_marked_dangerous( center_pos ) ) {
                notes_window_text.emplace_back( c_red, _( "DANGEROUS AREA!" ) );
            }
        }
    }
    if( has_debug_vision ||
        overmap_buffer.seen_more_than( center_pos, om_vision_level::details ) ) {
        for( const auto &npc_ptr : npcs_near_player ) {
            if( !npc_ptr->marked_for_death && npc_ptr->pos_abs_omt() == center_pos &&
                !npc_ptr->guaranteed_hostile() ) {
                notes_window_text.emplace_back( npc_ptr->basic_symbol_color(), npc_ptr->get_name() );
            }
        }
    }
    for( om_vehicle &v : overmap_buffer.get_vehicle( center_pos ) ) {
        notes_window_text.emplace_back( c_white, v.name );
    }
    return notes_window_text;
}

void collect_om_labels( const tripoint_abs_omt &center_pos,
                        const inclusive_cuboid<tripoint_abs_omt> &overmap_area,
                        const point &s, std::vector<om_snapshot_label> &out_labels )
{
    const int span_x = std::max( s.x, overmap_area.p_max.x() - overmap_area.p_min.x() + 1 );
    const int span_y = std::max( s.y, overmap_area.p_max.y() - overmap_area.p_min.y() + 1 );
    const int radius = project_to<coords::sm>( tripoint_abs_omt( std::max( span_x, span_y ),
                       0, 0 ) ).x() / 2;
    for( const city_reference &city : overmap_buffer.get_cities_near(
             project_to<coords::sm>( center_pos ), radius ) ) {
        const tripoint_abs_omt city_center = project_to<coords::omt>( city.abs_sm_pos );
        if( !ui::omap::label_visible_at_z( city_center.z(), center_pos.z() ) ) {
            continue;
        }
        const tripoint_abs_omt city_on_view( city_center.xy(), overmap_area.p_min.z() );
        if( overmap_buffer.seen_more_than( city_center, om_vision_level::outlines ) &&
            overmap_area.contains( city_on_view ) ) {
            out_labels.push_back( om_snapshot_label{ city.abs_sm_pos, city.city->name } );
        }
    }
    for( const camp_reference &camp : overmap_buffer.get_camps_near(
             project_to<coords::sm>( center_pos ), radius ) ) {
        const tripoint_abs_omt camp_center = project_to<coords::omt>( camp.abs_sm_pos );
        if( !ui::omap::label_visible_at_z( camp_center.z(), center_pos.z() ) ) {
            continue;
        }
        const tripoint_abs_omt camp_on_view( camp_center.xy(), overmap_area.p_min.z() );
        if( overmap_buffer.seen_more_than( camp_center, om_vision_level::outlines ) &&
            overmap_area.contains( camp_on_view ) ) {
            out_labels.push_back( om_snapshot_label{ camp.abs_sm_pos, camp.camp->camp_name() } );
        }
    }
}

std::pair<std::string, bool> resolve_omt_id_rotation_and_subtile(
    const tripoint_abs_omt &omp, int &rota, int &subtile )
{
    auto oter_at = []( const tripoint_abs_omt & p ) {
        oter_id cur_ter = overmap_buffer.ter_existing( p );
        const om_vision_level vision = overmap_buffer.seen( p );
        if( vision != om_vision_level::unseen && cur_ter->blends_adjacent( vision ) ) {
            overmapbuffer &omb = ( g != nullptr && g->runtime().overmaps() != nullptr ) ?
                                 *g->runtime().overmaps() : overmap_buffer;
            const oter_vision::blended_omt info = oter_vision::get_blended_omt_info( omb, p, vision );
            cur_ter = info.id;
        }
        if( !uistate.overmap_show_forest_trails &&
            ( cur_ter->get_type_id() == oter_type_forest_trail ) ) {
            return oter_id( "forest" );
        }
        return cur_ter;
    };

    const oter_id ot_id = oter_at( omp );
    const oter_t &ot = *ot_id;
    const oter_type_t &ot_type = *ot.get_type_id();
    auto get_neighborhood = [&oter_at, &omp]() -> std::array<oter_type_id, 4> {
        return {
            oter_at( omp + point::south )->get_type_id(),
            oter_at( omp + point::east )->get_type_id(),
            oter_at( omp + point::west )->get_type_id(),
            oter_at( omp + point::north )->get_type_id()
        };
    };

    if( ot_type.has_connections() ) {
        const std::array<oter_type_id, 4> neighborhood = get_neighborhood();
        char val = 0;
        for( int i = 0; i < 4; ++i ) {
            if( ot_type.connects_to( neighborhood[i] ) ) {
                val += 1 << i;
            }
        }
        ccb::domains::maps::get_rotation_and_subtile( val, -1, rota, subtile );
    } else if( ot_type.has_flag( oter_flags::water ) &&
               !ot_type.has_flag( oter_flags::river_tile ) ) {
        const std::array<oter_type_id, 4> neighborhood = get_neighborhood();
        char val = 0;
        for( int i = 0; i < 4; ++i ) {
            if( neighborhood[i]->has_flag( oter_flags::water ) ) {
                val += 1 << i;
            }
        }
        ccb::domains::maps::get_rotation_and_subtile( val, -1, rota, subtile );
    } else {
        ot.get_rotation_and_subtile( rota, subtile );
    }

    const om_vision_level vision = overmap_buffer.seen( omp );
    const std::string id = ot_id->get_tileset_id( vision );
    const bool is_omt = id.substr( 0, 3 ) == "om#";
    return std::make_pair( id.substr( 3 ), is_omt );
}

void resolve_om_tile_base( avatar &you, const tripoint_abs_omt &omp,
                           const om_vision_level vision, const bool viewing_weather,
                           const int sight_points, om_snapshot_tile &out )
{
    if( viewing_weather ) {
        const tripoint_abs_omt omp_sky( omp.xy(), OVERMAP_HEIGHT );
        if( uistate.overmap_debug_weather ||
            ccb::domains::character::overmap_los( you, omp_sky, sight_points * 2 ) ) {
            out.id = overmap_ui::get_weather_at_point( omp_sky ).c_str();
            out.category = TILE_CATEGORY::OVERMAP_WEATHER;
        } else {
            out.id = "unexplored_terrain";
        }
        return;
    }
    if( vision == om_vision_level::unseen ) {
        out.id = "unknown_terrain";
        return;
    }
    bool is_omt = false;
    std::tie( out.id, is_omt ) = resolve_omt_id_rotation_and_subtile(
                                     omp, out.rotation, out.subtile );
    const map_extra_id mx = overmap_buffer.extra( omp );
    if( !mx.is_empty() && mx->visibility != map_extra_visibility::none ) {
        out.map_extra_id = mx.str();
    }
    if( !is_omt ) {
        out.category = TILE_CATEGORY::OVERMAP_VISION_LEVEL;
    }
    if( !overmap_buffer.ter_existing( omp )->can_see_down_through() ) {
        return;
    }
    for( int z = std::min( omp.z() - 1, OVERMAP_HEIGHT ); z >= -OVERMAP_DEPTH; --z ) {
        const tripoint_abs_omt lower( omp.xy(), z );
        if( overmap_buffer.seen( lower ) == om_vision_level::unseen ) {
            break;
        }
        if( !overmap_buffer.ter_existing( lower )->can_see_down_through() ) {
            const std::pair<std::string, bool> lower_info =
                resolve_omt_id_rotation_and_subtile( lower, out.rotation, out.subtile );
            out.id = lower_info.first;
            out.category = lower_info.second ? TILE_CATEGORY::OVERMAP_TERRAIN :
                           TILE_CATEGORY::OVERMAP_VISION_LEVEL;
            out.ground_z_offset = omp.z() - z;
            break;
        }
    }
}

om_snapshot_tile capture_om_snapshot_tile(
    avatar &you,
    const tripoint_abs_omt &omp,
    const OvermapRenderSnapshot &snap,
    const int sight_points,
    const bool showhordes,
    const bool show_map_revealed,
    const bool has_clairvoyance,
    const bool place_mode,
    const std::unordered_set<tripoint_abs_omt> &revealed_highlights )
{
    const om_vision_level vision = overmap_buffer.seen( omp );
    const tripoint_abs_omt ground_omp( omp.xy(), std::min( omp.z(), 0 ) );
    const bool los = overmap_buffer.seen_more_than( ground_omp, om_vision_level::details ) &&
                     ( ccb::domains::character::overmap_los( you, ground_omp, sight_points ) ||
                       uistate.overmap_debug_mongroup || has_clairvoyance );

    om_snapshot_tile tile;
    tile.omp = omp;
    tile.ll = overmap_buffer.is_explored( omp ) ? lit_level::LOW : lit_level::LIT;
    resolve_om_tile_base( you, omp, vision, snap.viewing_weather, sight_points, tile );

    if( snap.draw_overlays && show_map_revealed &&
        revealed_highlights.find( omp ) != revealed_highlights.end() ) {
        tile.highlight = true;
    }
    if( vision != om_vision_level::unseen ) {
        const int horde_size = showhordes && los
                               ? overmap_buffer.get_horde_size( ground_omp,
                                       horde_map_flavors::active | horde_map_flavors::idle )
                               : 0;
        if( snap.draw_overlays && uistate.overmap_debug_mongroup &&
            horde_size < HORDE_VISIBILITY_SIZE ) {
            const std::vector<std::unordered_map<tripoint_abs_ms, horde_entity> *> hordes =
                overmap_buffer.hordes_at( ground_omp );
            tile.debug_zombie_badge = !hordes.empty();
        }
        if( showhordes && los ) {
            tile.horde_size = horde_size;
        }
    }
    if( place_mode && overmap_ui::is_generated_omt( omp.xy() ) ) {
        tile.place_highlight = true;
    }
    if( snap.draw_overlays && overmap_buffer.has_vehicle( omp ) ) {
        tile.has_vehicle = true;
        tile.vehicle_tile_id = overmap_buffer.get_vehicle_tile_id( omp );
        tile.vehicle_ter_sym = overmap_buffer.get_vehicle_ter_sym( omp );
    }
    if( snap.draw_overlays && overmap_buffer.has_tracked_pet( omp ) ) {
        tile.has_tracked_pet = true;
    }
    if( snap.draw_overlays && uistate.overmap_show_map_notes ) {
        if( overmap_buffer.has_note( omp ) ) {
            nc_color ter_color = c_black;
            std::string ter_sym = " ";
            std::tie( ter_sym, ter_color, std::ignore ) =
                overmap_ui::get_note_display_info( overmap_buffer.note( omp ) );
            tile.note_tile_id = "note_" + ter_sym + "_" + string_from_color( ter_color );
        } else if( overmap_buffer.is_marked_dangerous( omp ) ) {
            tile.note_tile_id = "note_X_red";
        }
    }
    return tile;
}

void capture_om_snapshot_previews( const tripoint_abs_omt &center_pos, OvermapRenderSnapshot &snap )
{
    if( uistate.place_terrain ) {
        const oter_t &terrain = *uistate.place_terrain->id;
        int rotation = 0;
        int subtile = 0;
        terrain.get_rotation_and_subtile( rotation, subtile );
        snap.previews.push_back( om_snapshot_preview_tile{
            global_omt_to_draw_position( center_pos ),
            terrain.get_type_id().str(), TILE_CATEGORY::NONE, "", subtile, rotation
        } );
    }
    if( uistate.place_special ) {
        for( const overmap_special_terrain &s_ter : uistate.place_special->preview_terrains() ) {
            if( s_ter.p.z() == 0 ) {
                const point_rel_omt rp( om_direction::rotate( s_ter.p.xy(), uistate.omedit_rotation ) );
                const oter_t &terrain = *s_ter.terrain->get_rotated( uistate.omedit_rotation );
                int rotation = 0;
                int subtile = 0;
                terrain.get_rotation_and_subtile( rotation, subtile );
                snap.previews.push_back( om_snapshot_preview_tile{
                    global_omt_to_draw_position( center_pos + rp ),
                    terrain.get_type_id().str(), TILE_CATEGORY::OVERMAP_TERRAIN,
                    "overmap_terrain", 0, rotation
                } );
            }
        }
    }
}

void capture_om_snapshot_actors_and_paths(
    avatar &you,
    const tripoint_abs_omt &center_pos,
    const inclusive_cuboid<tripoint_abs_omt> &full_om_tile_area,
    const bool has_debug_vision,
    const std::vector<shared_ptr_fast<npc>> &npcs_near_player,
    OvermapRenderSnapshot &snap )
{
    for( const shared_ptr_fast<npc> &guy : npcs_near_player ) {
        const tripoint_abs_omt &guy_loc = guy->pos_abs_omt();
        if( guy_loc.z() == center_pos.z() &&
            ( has_debug_vision || overmap_buffer.seen_more_than( guy_loc, om_vision_level::details ) ) &&
            !guy->guaranteed_hostile() ) {
            snap.actors.push_back( om_snapshot_actor{
                global_omt_to_draw_position( guy_loc ),
                capture_character_render_view( *guy, FacingDirection::NONE )
            } );
        }
    }
    snap.actors.push_back( om_snapshot_actor{
        global_omt_to_draw_position( you.pos_abs_omt() ),
        capture_character_render_view( you, FacingDirection::NONE )
    } );

    if( !snap.draw_overlays ) {
        return;
    }
    for( const tripoint_abs_omt &pos : you.mind().omt_path ) {
        if( pos.z() == center_pos.z() ) {
            snap.path_highlights.push_back( global_omt_to_draw_position( pos ) );
        }
    }
    if( g->follower_path_to_show ) {
        for( const tripoint_abs_omt &pos : g->follower_path_to_show->mind().omt_path ) {
            if( pos.z() == center_pos.z() ) {
                snap.path_highlights.push_back( global_omt_to_draw_position( pos ) );
            }
        }
    }
    snap.mission_arrow = compute_mission_arrow( you, full_om_tile_area, center_pos );
}

} // namespace

std::pair<std::string, bool> cata_tiles::get_omt_id_rotation_and_subtile(
    const tripoint_abs_omt &omp, int &rota, int &subtile )
{
    return resolve_omt_id_rotation_and_subtile( omp, rota, subtile );
}

tripoint_abs_omt resolve_overmap_view_center( const tripoint_abs_omt &center_abs_omt )
{
    if( g != nullptr && g->overmap_data.overmap_only_auto_travel ) {
        return get_avatar().pos_abs_omt();
    }
    return center_abs_omt;
}

OvermapRenderSnapshot capture_overmap_render_snapshot(
    cata_tiles &/*tiles*/,
    const tripoint_abs_omt &center_pos,
    const point &s,
    const half_open_rectangle<point> &any_tile_range,
    const half_open_rectangle<point> &full_base_range,
    const bool blink )
{
    OvermapRenderSnapshot snap;
    if( g == nullptr ) {
        return snap;
    }
    avatar &you = get_avatar();
    snap.overmap_only_auto_travel = g->overmap_data.overmap_only_auto_travel;
    snap.center_pos = center_pos;
    snap.s = s;
    snap.any_tile_range = any_tile_range;
    snap.origin = center_pos - point( s.x / 2, s.y / 2 );
    snap.viewing_weather = uistate.overmap_debug_weather || uistate.overmap_visible_weather;
    snap.draw_overlays = blink || snap.overmap_only_auto_travel;
    snap.banner_message = g->overmap_data.message;

    const inclusive_cuboid<tripoint_abs_omt> overmap_area(
        snap.origin + any_tile_range.p_min,
        snap.origin + any_tile_range.p_max + point::north_west );
    const inclusive_cuboid<tripoint_abs_omt> full_om_tile_area(
        snap.origin + full_base_range.p_min,
        snap.origin + full_base_range.p_max + point::north_west );

    const bool has_debug_vision = you.has_trait( trait_DEBUG_NIGHTVISION );
    const int sight_points = has_debug_vision ? 100 :
                             ccb::domains::character::overmap_modified_sight_range(
                                 you, g->light_level( you.posz() ) );
    const bool showhordes = uistate.overmap_show_hordes;
    const bool show_map_revealed = uistate.overmap_show_revealed_omts;
    const std::unordered_set<tripoint_abs_omt> &revealed_highlights =
        you.progression().map_revealed_omts;
    const bool has_clairvoyance = you.has_trait( trait_DEBUG_CLAIRVOYANCE );
    const bool place_mode = static_cast<bool>( uistate.place_terrain ) ||
                            static_cast<bool>( uistate.place_special );

    const int rows = std::max( 0, any_tile_range.p_max.y - any_tile_range.p_min.y );
    const int cols = std::max( 0, any_tile_range.p_max.x - any_tile_range.p_min.x );
    snap.tiles.reserve( static_cast<std::size_t>( rows ) * static_cast<std::size_t>( cols ) );

    for( int row = any_tile_range.p_min.y; row < any_tile_range.p_max.y; ++row ) {
        for( int col = any_tile_range.p_min.x; col < any_tile_range.p_max.x; ++col ) {
            snap.tiles.push_back( capture_om_snapshot_tile(
                                      you, snap.origin + point( col, row ), snap, sight_points,
                                      showhordes, show_map_revealed, has_clairvoyance,
                                      place_mode, revealed_highlights ) );
        }
    }

    capture_om_snapshot_previews( center_pos, snap );
    const auto npcs_near_player = overmap_buffer.get_npcs_near_player( sight_points );
    capture_om_snapshot_actors_and_paths(
        you, center_pos, full_om_tile_area, has_debug_vision, npcs_near_player, snap );

    if( !snap.viewing_weather && uistate.overmap_show_city_labels ) {
        collect_om_labels( center_pos, overmap_area, s, snap.labels );
    }
    snap.notes_window_text = collect_om_center_notes(
                                 center_pos, snap.overmap_only_auto_travel,
                                 snap.viewing_weather, has_debug_vision, npcs_near_player );
    return snap;
}

#endif // TILES
