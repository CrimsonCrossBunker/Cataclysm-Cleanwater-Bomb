#include <algorithm>
#include <array>
#include <bitset>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/android_hud.h"
    #include "core/android_ui_mode.h"
#endif
#include "domains/worldgen/ascii_art.h"
#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/map/map_internal.h"
#include "domains/map/drawing_primitives.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/systems/filesystem.h"
#include "domains/items/flag.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/systems/game_constants.h"
#include "legacy_frontends/menus/game_ui.h"
#include "domains/iexamine/iexamine.h"
#include "imgui/imgui.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/items/item_factory.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/menus/game_tile_info_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/legacy_prompt_ports.h"
#include "legacy_frontends/menus/live_view.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/vehicle_ui.h"
#include "domains/map/lightmap.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monattack.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/output_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/systems/path_info.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/speed_description.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/timed_event.h"
#include "domains/map/tileray.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#if !defined(TUI)
    #include "legacy_frontends/curses/cursesport.h"
#endif
#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdl_utils.h"
    #include "domains/creatures/monster_ops.h"
#endif

enum class om_vision_level : int8_t;

enum class om_vision_level : int8_t;

static const efftype_id effect_ridden_ui( "ridden" );
static const flag_id json_flag_CANNOT_MOVE_ui( "CANNOT_MOVE" );
static const trap_str_id tr_unfinished_construction_ui( "tr_unfinished_construction" );
static const trait_id trait_INATTENTIVE_ui( "INATTENTIVE" );

static const std::map<creature_size, translation> monster_size_names_ui {
    { creature_size::tiny, to_translation( "size adj", "tiny" ) },
    { creature_size::small, to_translation( "size adj", "small" ) },
    { creature_size::medium, to_translation( "size adj", "medium" ) },
    { creature_size::large, to_translation( "size adj", "large" ) },
    { creature_size::huge, to_translation( "size adj", "huge" ) }
};

namespace
{

std::optional<char32_t> get_map_memory_symbol_at( const tripoint_bub_ms &p )
{
    const memorized_tile &mt =
        ccb::domains::character::get_memorized_tile( get_avatar(), get_map().get_abs( p ) );
    if( mt.symbol != 0 ) {
        return mt.symbol;
    }
    return std::nullopt;
}

} // namespace

static void draw_map_background( const catacurses::window &w, const tripoint_bub_ms &p )
{
    int sym = ' ';
    nc_color col = c_black;
    if( const std::optional<char32_t> memorized_symbol = get_map_memory_symbol_at( p ) ) {
        sym = *memorized_symbol;
        col = c_brown;
    }
    wputch( w, col, sym );
}

static bool draw_map_vision_effect( const catacurses::window &w, const visibility_type vis )
{
    nc_color col;
    switch( vis ) {
        case visibility_type::LIT:
            col = c_light_gray;
            break;
        case visibility_type::BOOMER:
            col = c_pink;
            break;
        case visibility_type::BOOMER_DARK:
            col = c_magenta;
            break;
        default:
            return false;
    }
    wputch( w, col, '#' );
    return true;
}

static void memorize_out_of_view_tiles( map &here, const catacurses::window &w,
                                        const tripoint_bub_ms &center,
                                        const half_open_rectangle<point_bub_ms> &display,
                                        const visibility_variables &cache,
                                        const cata::mdarray<lit_level, point_bub_ms> &visibility_cache )
{
    drawsq_params mm_params = drawsq_params().memorize( true ).output( false );
    for( int y = 0; y < MAPSIZE_Y; y++ ) {
        for( int x = 0; x < MAPSIZE_X; x++ ) {
            const tripoint_bub_ms p( x, y, center.z() );
            if( display.contains( p.xy() ) ) {
                continue;
            }
            const lit_level lighting = visibility_cache[p.x()][p.y()];
            if( ccb::domains::maps::get_visibility( here, lighting, cache ) != visibility_type::CLEAR ) {
                continue;
            }
            const const_maptile curr_maptile =
                ccb::domains::maps::maptile_at_internal( const_cast<const map &>( here ), p );
            mm_params.low_light( lighting == lit_level::LOW )
            .bright_light( lighting == lit_level::BRIGHT );
            map_draw_ui::draw_maptile( here, w, p, curr_maptile, mm_params );
        }
    }
}

void map_draw_ui::draw( map &here, const catacurses::window &w, const tripoint_bub_ms &center )
{
    if( is_draw_tiles_mode() ) {
        return;
    }

    g->reset_light_level();
    here.update_visibility_cache( center.z() );
    const visibility_variables &cache = here.get_visibility_variables_cache();
    const auto &visibility_cache = here.get_cache_ref( center.z() ).visibility_cache;

    int wnd_h = getmaxy( w );
    int wnd_w = getmaxx( w );
    const tripoint_bub_ms offs = center - tripoint_rel_ms( wnd_w / 2, wnd_h / 2, 0 );

    const point_bub_ms min_mm_reg{ std::min( 0, offs.x() ), std::min( 0, offs.y() ) };
    const point_bub_ms max_mm_reg{ std::max( MAPSIZE_X, offs.x() + wnd_w ),
                                   std::max( MAPSIZE_Y, offs.y() + wnd_h ) };
    avatar &player_character = get_avatar();
    ccb::domains::character::prepare_map_memory_region(
        player_character,
        here.get_abs( { min_mm_reg, center.z() } ),
        here.get_abs( { max_mm_reg, center.z() } ) );

    drawsq_params params = drawsq_params().memorize( true );
    for( int wy = 0; wy < wnd_h; wy++ ) {
        for( int wx = 0; wx < wnd_w; wx++ ) {
            wmove( w, point( wx, wy ) );
            const tripoint_bub_ms p = offs + tripoint_rel_ms( wx, wy, 0 );
            if( !here.inbounds( p ) ) {
                draw_map_background( w, p );
                continue;
            }
            const lit_level lighting = visibility_cache[p.x()][p.y()];
            const visibility_type vis = ccb::domains::maps::get_visibility( here, lighting, cache );
            if( draw_map_vision_effect( w, vis ) ) {
                continue;
            }
            if( vis == visibility_type::HIDDEN || vis == visibility_type::DARK ) {
                draw_map_background( w, p );
                continue;
            }
            const const_maptile curr_maptile =
                ccb::domains::maps::maptile_at_internal( const_cast<const map &>( here ), p );
            params.low_light( lighting == lit_level::LOW )
            .bright_light( lighting == lit_level::BRIGHT );
            if( !draw_maptile( here, w, p, curr_maptile, params ) ) {
                const const_maptile tile_below =
                    ccb::domains::maps::maptile_at_internal( const_cast<const map &>( here ), p + tripoint::below );
                draw_from_above( here, w, p + tripoint::below, tile_below, params );
            }
        }
    }

    half_open_rectangle<point_bub_ms> display( offs.xy(), offs.xy() + point( wnd_w, wnd_h ) );
    memorize_out_of_view_tiles( here, w, center, display, cache, visibility_cache );
}

void map_draw_ui::drawsq( const map &here, const catacurses::window &w, const tripoint_bub_ms &p,
                          const drawsq_params &params )
{
    if( is_draw_tiles_mode() ) {
        if( params.highlight() ) {
            g->draw_highlight( p );
        }
        return;
    }

    if( !here.inbounds( p ) ) {
        return;
    }

    const ccb::sim::WorldRuntime *const wr = here.world() != nullptr ? here.world() :
            ( g != nullptr ? &g->runtime() : nullptr );
    const tripoint_bub_ms fallback_center = ( wr != nullptr && wr->primary_avatar() != nullptr ) ?
                                            wr->u().pos_bub() : tripoint_bub_ms::zero;
    const tripoint_bub_ms view_center = params.center_or( fallback_center );
    const int k = p.x() + getmaxx( w ) / 2 - view_center.x();
    const int j = p.y() + getmaxy( w ) / 2 - view_center.y();
    if( k < 0 || k >= getmaxx( w ) || j < 0 || j >= getmaxy( w ) ) {
        return;
    }
    wmove( w, point( k, j ) );

    const const_maptile tile = here.maptile_at( p );
    if( draw_maptile( here, w, p, tile, params ) ) {
        return;
    }

    tripoint_bub_ms below( p + tripoint::below );
    const const_maptile tile_below = here.maptile_at( below );
    draw_from_above( here, w, below, tile_below, params );
}

static int cycle_cosmetic_glyph( std::mt19937 &rng )
{
    static constexpr std::array<int, 5> glyphs = { '*', '0', '8', '&', '+' };
    static std::uniform_int_distribution<int> dist( 0, 4 );
    return glyphs[dist( rng )];
}

static bool resolve_maptile_trap_and_field( const map &here, const tripoint_bub_ms &p,
        const const_maptile &curr_maptile, const avatar &player_character,
        int &sym, int &memory_sym, nc_color &tercol )
{
    const trap &curr_trap = curr_maptile.get_trap().obj();
    if( curr_trap.can_see( p, player_character ) ) {
        tercol = curr_trap.color;
        if( curr_trap.sym == '%' ) {
            static std::mt19937 tile_info_cosmetic_rng( 0x5eed1235u );
            memory_sym = sym = cycle_cosmetic_glyph( tile_info_cosmetic_rng );
        } else {
            memory_sym = sym = curr_trap.sym;
        }
    }
    if( ccb::domains::maps::partial_con_at( const_cast<map &>( here ), p ) != nullptr ) {
        tercol = tr_unfinished_construction_ui->color;
        memory_sym = sym = tr_unfinished_construction_ui->sym;
    }
    const field &curr_field = curr_maptile.get_field();
    if( curr_field.field_count() <= 0 ) {
        return false;
    }
    const field_type_id &fid = curr_field.displayed_field_type();
    const field_entry *fe = curr_field.find_field( fid );
    const std::string field_symbol = fid->get_symbol();
    if( field_symbol == "&" || fe == nullptr ) {
        return false;
    }
    if( field_symbol == "*" ) {
        static std::mt19937 field_cosmetic_rng( 0x5eed1235u );
        memory_sym = sym = cycle_cosmetic_glyph( field_cosmetic_rng );
        return false;
    }
    const bool draw_item_sym = ( field_symbol == "%" );
    if( !draw_item_sym && ( fid.obj().priority > 1 || sym == '.' ) ) {
        memory_sym = sym = static_cast<uint8_t>( field_symbol[0] );
    }
    tercol = fe->color();
    return draw_item_sym;
}

static nc_color apply_maptile_colors( const avatar &player_character, const drawsq_params &param,
                                      nc_color tercol, bool hi, bool graf )
{
    const auto u_vision = ccb::domains::character::get_vision_modes( player_character );
    if( u_vision[BOOMERED] ) {
        tercol = c_magenta;
    } else if( u_vision[NV_GOGGLES] ) {
        tercol = param.bright_light() ? c_white : c_light_green;
    } else if( param.low_light() || u_vision[DARKNESS] ) {
        tercol = c_dark_gray;
    }

    if( param.highlight() ) {
        return invert_color( tercol );
    }
    if( hi ) {
        return hilite( tercol );
    }
    if( graf ) {
        return red_background( tercol );
    }
    return tercol;
}

bool map_draw_ui::draw_maptile( const map &here, const catacurses::window &w,
                                const tripoint_bub_ms &p, const const_maptile &curr_maptile,
                                const drawsq_params &params )
{
    drawsq_params param = params;
    const ter_t &curr_ter = params.terrain_override().is_null()
                            ? curr_maptile.get_ter_t() : params.terrain_override().obj();
    const furn_id actual_furn = curr_maptile.get_furn();
    const std::optional<furn_id> vehicle_ladder_furn =
        params.furniture_override().is_null() && !actual_furn ?
        ccb::domains::maps::vehicle_ladder_furniture_at( here, p ) : std::nullopt;
    const furn_t *curr_furn = &curr_maptile.get_furn_t();
    if( !params.furniture_override().is_null() ) {
        curr_furn = &params.furniture_override().obj();
    } else if( vehicle_ladder_furn ) {
        curr_furn = &vehicle_ladder_furn->obj();
    }

    const time_point now = calendar::turn;
    int sym = curr_ter.has_flag( ter_furn_flag::TFLAG_AUTO_WALL_SYMBOL )
              ? ccb::domains::maps::determine_wall_corner( here, p )
              : curr_ter.symbol( now );
    int memory_sym = sym;
    nc_color tercol = curr_ter.color( now );
    ccb::internal::game_split::apply_slope_glyph( here, p, sym );

    avatar &player_character = get_avatar();
    if( curr_furn->id ) {
        sym = curr_furn->symbol( now );
        tercol = curr_furn->color( now );
        if( !vehicle_ladder_furn && !( player_character.get_grab_type() == object_type::FURNITURE &&
                                       p == player_character.pos_bub() + player_character.body_state().grab_point ) ) {
            memory_sym = sym;
        }
    }
    if( curr_ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
        curr_ter.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) && !player_character.is_underwater() ) {
        param.show_items( false );
    }

    const bool draw_item_sym = resolve_maptile_trap_and_field(
                                   here, p, curr_maptile, player_character, sym, memory_sym, tercol );

    bool hi = false;
    std::string item_sym;
    if( param.show_items() && curr_maptile.get_item_count() > 0 &&
        ccb::domains::maps::sees_some_items( here, p, player_character ) ) {
        if( sym != '.' && sym != '%' && !draw_item_sym ) {
            hi = true;
        } else {
            item_sym = curr_maptile.get_uppermost_item().symbol();
            if( !draw_item_sym ) {
                tercol = curr_maptile.get_uppermost_item().color();
            }
            if( curr_maptile.get_item_count() > 1 ) {
                param.highlight( !param.highlight() );
            }
        }
    }

    int veh_part = 0;
    const vehicle *veh = ccb::domains::maps::veh_at_internal( here, p, veh_part );
    if( veh != nullptr ) {
        const vpart_display vd = veh->is_subtile()
                                 ? ccb::domains::vehicles::interaction::get_display_of_world_tile(
                                     *veh, veh->part( veh_part ).precalc[0] )
                                 : ccb::domains::vehicles::interaction::get_display_of_tile(
                                     *veh, veh->part( veh_part ).mount_pos3() );
        sym = vd.symbol_curses;
        tercol = vd.color;
        item_sym.clear();
        if( !veh->forward_velocity() && !veh->player_in_control( here, player_character ) &&
            !( player_character.get_grab_type() == object_type::VEHICLE &&
               veh->get_points().count( ( player_character.pos_abs() +
                                          player_character.body_state().grab_point ) ) ) ) {
            memory_sym = sym;
        }
        if( !vd.carried_furn.empty() ) {
            furn_str_id furn( vd.carried_furn );
            sym = furn->symbol( now );
            tercol = furn->color( now );
        }
    }

    if( param.memorize() && ccb::domains::maps::memory_cache_ter_is_dirty( here, p ) ) {
        ccb::domains::character::memorize_symbol( player_character, here.get_abs( p ), memory_sym );
        ccb::domains::maps::memory_cache_ter_set_dirty( here, p, false );
    }

    tercol = apply_maptile_colors( player_character, param, tercol, hi, curr_maptile.has_graffiti() );
    if( item_sym.empty() && sym == ' ' ) {
        if( !here.supports_zlevels() || p.z() <= here.min_z() ||
            !curr_ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
            tercol = c_black;
        } else {
            return false;
        }
    }
    if( params.output() ) {
        if( item_sym.empty() ) {
            wputch( w, tercol, sym );
        } else {
            wprintz( w, tercol, item_sym );
        }
    }
    return true;
}

void map_draw_ui::draw_from_above( const map &here, const catacurses::window &w,
                                   const tripoint_bub_ms &p, const const_maptile &curr_tile,
                                   const drawsq_params &params )
{
    static const int AUTO_WALL_PLACEHOLDER = 2;

    nc_color tercol = c_dark_gray;
    int sym = ' ';

    const ter_t &curr_ter = curr_tile.get_ter_t();
    const furn_id actual_furn = curr_tile.get_furn();
    const std::optional<furn_id> vehicle_ladder_furn = !actual_furn ?
            ccb::domains::maps::vehicle_ladder_furniture_at( here,  p ) : std::nullopt;
    const furn_t *curr_furn = vehicle_ladder_furn ? &vehicle_ladder_furn->obj() :
                              &curr_tile.get_furn_t();
    int part_below;
    const vehicle *veh;
    const time_point now = calendar::turn;
    if( curr_furn->has_flag( ter_furn_flag::TFLAG_SEEN_FROM_ABOVE ) ) {
        sym = curr_furn->symbol( now );
        tercol = curr_furn->color( now );
    } else if( curr_furn->movecost < 0 ) {
        sym = '.';
        tercol = curr_furn->color( now );
    } else if( ( veh = ccb::domains::maps::veh_at_internal( here,  p, part_below ) ) != nullptr ) {
        const vpart_position vpp( const_cast<vehicle &>( *veh ), part_below );
        const vpart_display vd = ccb::domains::vehicles::interaction::get_display_of_tile( *( veh ),
                                 vpp.mount_pos3(), true, true, true );
        const int roof = veh->roof_at_part( part_below );
        sym = vd.symbol_curses;
        tercol = roof >= 0 || vpp.obstacle_at_part() ? c_light_gray : c_light_gray_cyan;
    } else if( curr_ter.has_flag( ter_furn_flag::TFLAG_SEEN_FROM_ABOVE ) ) {
        if( curr_ter.has_flag( ter_furn_flag::TFLAG_AUTO_WALL_SYMBOL ) ) {
            sym = AUTO_WALL_PLACEHOLDER;
        } else if( curr_ter.has_flag( ter_furn_flag::TFLAG_RAMP ) ) {
            sym = '>';
        } else {
            sym = curr_ter.symbol( now );
        }
        tercol = curr_ter.color( now );
    } else if( curr_ter.movecost == 0 ) {
        sym = '.';
        tercol = curr_ter.color( now );
    } else if( !curr_ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        sym = '.';
        if( curr_ter.color( now ) != c_cyan ) {
            tercol = cyan_background( curr_ter.color( now ) );
        } else {
            tercol = c_black_cyan;
        }
    } else {
        sym = curr_ter.symbol( now );
        tercol = curr_ter.color( now );
    }

    if( sym == AUTO_WALL_PLACEHOLDER ) {
        sym = ccb::domains::maps::determine_wall_corner( here,  p );
    }

    const std::bitset<NUM_VISION_MODES> &u_vision = ccb::domains::character::get_vision_modes(
                get_player_character() );
    if( u_vision[BOOMERED] ) {
        tercol = c_magenta;
    } else if( u_vision[NV_GOGGLES] ) {
        tercol = params.bright_light() ? c_white : c_light_green;
    } else if( params.low_light() || u_vision[DARKNESS] ) {
        tercol = c_dark_gray;
    }

    if( params.highlight() ) {
        tercol = invert_color( tercol );
    }

    if( params.output() ) {
        wputch( w, tercol, sym );
    }
}

int creature_ui::print_monster_info( const monster &m, const catacurses::window &w, int vStart,
                                     int vLines, int column )
{
    const map &here = get_map();

    const int vEnd = vStart + vLines;
    const int max_width = getmaxx( w ) - column - 1;
    std::ostringstream oss;

    mvwprintz( w, point( column, vStart++ ), c_light_blue, _( "-----CREATURE-----" ) );

    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        const mod_manager *const mman = ( g != nullptr && g->runtime().worlds() != nullptr ) ?
                                        &g->runtime().worlds()->get_mod_manager() : nullptr;
        const std::string origin = get_origin( m.type->src, mman );
        if( !origin.empty() ) {
            oss << get_tag_from_color( c_white ) << origin << "</color>\n";
        }
    }

    if( debug_mode ) {
        oss << colorize( m.type->id.str(), c_white ) << "\n";
    }

    nc_color bar_color = c_white;
    std::string bar_str;
    m.get_HP_Bar( bar_color, bar_str );
    oss << get_tag_from_color( bar_color ) << bar_str << "</color>";
    oss << "<color_white>" << std::string( 5 - utf8_width( bar_str ), '.' ) << "</color> ";
    oss << get_tag_from_color( m.basic_symbol_color() ) << m.name() << "</color> ";
    oss << "<color_h_white>" << ccb::domains::creatures::get_effect_status( m ) << "</color>";
    vStart += fold_and_print( w, point( column, vStart ), max_width, c_white, oss.str() );

    Character &pc = get_player_character();
    bool sees_player = m.sees( here, pc );
    const bool player_knows = !pc.has_trait( trait_INATTENTIVE_ui );

    std::pair<std::string, nc_color> att = m.get_attitude();
    if( player_knows ) {
        mvwprintz( w, point( column, vStart++ ), att.second, att.first );
    }

    const std::string difficulty_str = debug_mode ?
                                       _( "Difficulty " ) + std::to_string( m.type->get_total_difficulty() ) :
                                       m.type->get_difficulty_description();
    vStart += fold_and_print( w, point( column, vStart ), max_width, c_white, difficulty_str );

    std::string senses_str = sees_player ? _( "Can see to your current location" ) :
                             _( "Can't see to your current location" );

    if( player_knows ) {
        vStart += fold_and_print( w, point( column, vStart ), max_width, player_knows &&
                                  sees_player ? c_red : c_green,
                                  senses_str );
    }

    const std::string speed_desc = monster::speed_description(
                                       pc,
                                       m.speed_rating(),
                                       m.has_flag( mon_flag_IMMOBILE ) || m.has_flag( json_flag_CANNOT_MOVE_ui ),
                                       m.type->speed_desc );
    vStart += fold_and_print( w, point( column, vStart ), max_width, c_white, speed_desc );

    std::vector<std::string> lines = foldstring( m.type->get_description(), max_width );
    int numlines = lines.size();
    wattron( w, c_light_gray );
    for( int i = 0; i < numlines && vStart < vEnd; i++ ) {
        mvwprintw( w, point( column, vStart++ ), lines[i] );
    }

    if( !m.mission_fused.empty() ) {
        const std::string fused_desc = string_format( _( "Parts of %s protrude from its body." ),
                                       enumerate_as_string( m.mission_fused ) );
        lines = foldstring( fused_desc, max_width );
        numlines = lines.size();
        for( int i = 0; i < numlines && vStart < vEnd; i++ ) {
            mvwprintw( w, point( column, ++vStart ), lines[i] );
        }
    }
    wattroff( w, c_light_gray );

    if( !m.type->petfood.food.empty() ) {
        vStart += fold_and_print( w, point( column, vStart ), max_width, c_light_blue,
                                  _( "Seems to be familiar with people and could be tamed with:" ) );

        for( std::string food_category : m.type->petfood.food ) {
            std::vector<const itype *> food_items = Item_factory::find( [&]( const itype & t ) {
                return t.use_methods.count( "PETFOOD" ) && t.comestible &&
                       t.comestible->petfood.count( food_category );
            } );
            for( const itype *food_item_type : food_items ) {
                mvwprintz( w, point( column, ++vStart ), c_white, food_item_type->nname( 1 ) );
            }
        }
    }

    if( m.has_effect( effect_ridden_ui ) && m.mounted_player ) {
        mvwprintz( w, point( column, ++vStart ), c_white, _( "Rider: %s" ), m.mounted_player->disp_name() );
    }

    if( m.size_bonus > 0 ) {
        mvwprintz( w, point( column, ++vStart ), c_light_gray, _( " It is %s." ),
                   monster_size_names_ui.at( m.get_size() ) );
    }

    if( get_option<bool>( "ENABLE_ASCII_ART" ) ) {
        const ascii_art_id art = m.type->get_picture_id();
        if( art.is_valid() ) {
            for( const std::string &line : art->picture ) {
                fold_and_print( w, point( column, ++vStart ), max_width, c_white, line );
            }
        }
    }
    return ++vStart;
}

void monster::print_info_imgui() const
{
    const map &here = get_map();

    bool wrote_meta = false;
    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        const ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() :
                ( g != nullptr ? &g->runtime() : nullptr );
        const mod_manager *const mman = ( wr != nullptr && wr->worlds() != nullptr ) ?
                                        &wr->worlds()->get_mod_manager() : nullptr;
        const std::string origin = get_origin( type->src, mman );
        if( !origin.empty() ) {
            ImGui::TextUnformatted( origin.c_str() );
            wrote_meta = true;
        }
    }
    if( debug_mode ) {
        ImGui::TextUnformatted( type->id.c_str() );
        wrote_meta = true;
    }
    if( wrote_meta ) {
        ImGui::NewLine();
    }

    nc_color bar_color = c_white;
    std::string bar_str;
    get_HP_Bar( bar_color, bar_str );
    ImGui::TextColored( bar_color, "%s", bar_str.c_str() );
    std::string unbar_str = std::string( 5 - utf8_width( bar_str ), '.' );
    ImGui::SameLine( 0, 0 );
    ImGui::TextColored( c_white, "%s", unbar_str.c_str() );
    nc_color symbol_color = basic_symbol_color();
    ImGui::SameLine();
    ImGui::TextColored( symbol_color, "%s %s", name().c_str(),
                        ccb::domains::creatures::get_effect_status( *this ).c_str() );

    if( debug_mode ) {
        dialogue d( get_talker_for( const_cast<monster *>( this ) ), get_talker_for( get_avatar() ) );
        for( const std::pair<const std::string, mtype_special_attack> &attack : type->special_attacks ) {
            ImGui::Text( "%s: %g", attack.first.c_str(), attack.second->cooldown.evaluate( d ) );
        }
    }

    Character &pc = get_player_character();
    bool sees_player = sees( here, pc );
    const bool player_knows = !pc.has_trait( trait_INATTENTIVE_ui );

    std::pair<std::string, nc_color> att = get_attitude();
    if( player_knows ) {
        ImGui::TextColored( att.second, "%s", att.first.c_str() );
    }

    std::string senses_str = sees_player ? _( "Can see to your current location" ) :
                             _( "Can't see to your current location" );

    if( player_knows ) {
        cataimgui::draw_colored_text( senses_str, ( player_knows && sees_player ) ? c_red : c_green );
    }

    const std::string speed_desc = speed_description(
                                       pc,
                                       speed_rating(),
                                       has_flag( mon_flag_IMMOBILE ) || has_flag( json_flag_CANNOT_MOVE_ui ),
                                       type->speed_desc );
    cataimgui::draw_colored_text( speed_desc, c_white );

    ImGui::NewLine();
    ImGui::TextWrapped( "%s", type->get_description().c_str() );
    ImGui::NewLine();

    if( !mission_fused.empty() ) {
        const std::string fused_desc = string_format( _( "Parts of %s protrude from its body." ),
                                       enumerate_as_string( mission_fused ) );
        ImGui::TextWrapped( "%s", fused_desc.c_str() );
    }

    if( has_effect( effect_ridden_ui ) && mounted_player ) {
        ImGui::Text( _( "Rider: %s" ), mounted_player->disp_name().c_str() );
    }

    if( size_bonus > 0 ) {
        ImGui::Text( _( " It is %s." ), monster_size_names_ui.at( get_size() ).translated().c_str() );
    }

    if( get_option<bool>( "ENABLE_ASCII_ART" ) ) {
        const ascii_art_id art = type->get_picture_id();
        if( art.is_valid() ) {
            cataimgui::PushMonoFont();
            for( const std::string &line : art->picture ) {
                cataimgui::draw_colored_text( line, c_white );
            }
            ImGui::PopFont();
        }
    }
}

bool is_valid_in_w_terrain( const point_rel_ms &p )
{
    return p.x() >= 0 && p.x() < TERRAIN_WINDOW_WIDTH && p.y() >= 0 && p.y() < TERRAIN_WINDOW_HEIGHT;
}
