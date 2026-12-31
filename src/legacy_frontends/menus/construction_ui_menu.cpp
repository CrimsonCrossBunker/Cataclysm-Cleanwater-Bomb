#include "legacy_frontends/menus/construction_ui_internal.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/crafting/construction_group.h"
#include "domains/crafting/crafting_internal.h"
#include "domains/crafting/requirements.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/panels.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/quality_providers_ui.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/tileset_bridge.h"
#include "legacy_frontends/uistate.h"

#if defined(TILES)
    #include "domains/systems/cached_options.h"
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/frame_clock.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

namespace ccb::legacy_frontends::menus::construction_detail
{

namespace
{

const construction_category_id construction_category_ALL( "ALL" );
const construction_category_id construction_category_FILTER( "FILTER" );
const construction_group_str_id
construction_group_deconstruct_simple_furniture( "deconstruct_simple_furniture" );

std::string join_quality_labels( const std::vector<quality_requirement> &alternatives )
{
    std::vector<std::string> names;
    names.reserve( alternatives.size() );
    for( const quality_requirement &qr : alternatives ) {
        names.push_back( qr.to_string() );
    }
    return string_join( names, _( " OR " ) );
}

void collect_construction_quality_groups( const construction_group_str_id &group,
        std::vector<std::string> &labels,
        std::vector<std::vector<quality_requirement>> &groups )
{
    for( const construction *con : constructions_by_group( group ) ) {
        for( const std::vector<quality_requirement> &alternatives :
             con->requirements->get_qualities() ) {
            std::string label = join_quality_labels( alternatives );
            if( std::find( labels.begin(), labels.end(), label ) == labels.end() ) {
                labels.push_back( std::move( label ) );
                groups.push_back( alternatives );
            }
        }
    }
}

void draw_furniture_preview( const tripoint_bub_ms &loc, const std::string &post_id,
                             const bool blink_preview )
{
    if( is_draw_tiles_mode() ) {
        if( blink_preview ) {
            g->draw_furniture_override( loc, furn_str_id( post_id ) );
        }
        g->draw_highlight( loc );
        return;
    }
    map &here = get_map();
    map_draw_ui::drawsq( here, game_windows( *g ).w_terrain, loc,
                         drawsq_params().highlight( true )
                         .show_items( true )
                         .furniture_override( blink_preview
                                 ? furn_str_id( post_id )
                                 : furn_str_id::NULL_ID() ) );
}

void draw_terrain_preview( const tripoint_bub_ms &loc, const std::string &post_id,
                           const bool blink_preview )
{
    if( is_draw_tiles_mode() ) {
        if( blink_preview ) {
            g->draw_terrain_override( loc, ter_str_id( post_id ) );
        }
        g->draw_highlight( loc );
        return;
    }
    map &here = get_map();
    map_draw_ui::drawsq( here, game_windows( *g ).w_terrain, loc,
                         drawsq_params().highlight( true )
                         .show_items( true )
                         .terrain_override( blink_preview
                                            ? ter_str_id( post_id )
                                            : ter_str_id::NULL_ID() ) );
}

void update_construction_categories( construction_menu_state &s )
{
    s.update_cat = false;
    construction_group_str_id last_construction = construction_group_str_id::NULL_ID();
    if( s.isnew ) {
        s.filter = uistate.construction_filter;
        s.filter.clear();
        s.tabindex = uistate.construction_tab.is_valid()
                     ? uistate.construction_tab.id().to_i() : 0;
        if( uistate.last_construction.is_valid() ) {
            last_construction = uistate.last_construction;
        }
    } else if( s.select >= 0 && static_cast<size_t>( s.select ) < s.constructs.size() ) {
        last_construction = s.constructs[s.select];
    } else {
        s.filter.clear();
    }
    s.category_id = s.construct_cat[s.tabindex].id;
    if( s.category_id == construction_category_ALL ) {
        s.constructs = s.available;
    } else if( s.category_id == construction_category_FILTER ) {
        s.constructs.clear();
        std::copy_if( s.available.begin(), s.available.end(),
                      std::back_inserter( s.constructs ),
        [&]( const construction_group_str_id & group ) {
            return lcmatch( group->name(), s.filter );
        } );
    } else {
        s.constructs = s.cat_available[s.category_id];
    }
    s.select = 0;
    if( last_construction ) {
        const auto it = std::find( s.constructs.begin(), s.constructs.end(),
                                   last_construction );
        if( it != s.constructs.end() ) {
            s.select = std::distance( s.constructs.begin(), it );
        }
    }
}

void build_construction_notes( construction_menu_state &s )
{
    s.notes.clear();
    if( s.tabindex == s.tabcount - 1 && !s.filter.empty() ) {
        s.notes.push_back( string_format( _( "Press [<color_red>%s</color>] to clear filter." ),
                                          s.ctxt.get_desc( "RESET_FILTER" ) ) );
    }
    s.notes.push_back( string_format( _( "Press [<color_yellow>%s or %s</color>] to tab." ),
                                      s.ctxt.get_desc( "LEFT" ),
                                      s.ctxt.get_desc( "RIGHT" ) ) );
    s.notes.push_back( string_format( _( "Press [<color_yellow>%s</color>] to search." ),
                                      s.ctxt.get_desc( "FILTER" ) ) );
    std::string mode_name;
    if( s.filter_mode == 0 ) {
        mode_name = _( "All" );
    } else if( s.filter_mode == 1 ) {
        mode_name = _( "Ready (missing location)" );
    } else {
        mode_name = _( "Buildable here" );
    }
    s.notes.push_back( string_format(
                           _( "Filter: %s — Press [<color_yellow>%s</color>] to cycle." ),
                           colorize( mode_name, c_light_green ),
                           s.ctxt.get_desc( "TOGGLE_UNAVAILABLE_CONSTRUCTIONS" ) ) );
    s.notes.push_back( string_format(
                           _( "Press [<color_yellow>%s</color>] to list items for tool qualities." ),
                           s.ctxt.get_desc( "LIST_QUALITY_ITEMS" ) ) );
    s.notes.push_back( string_format(
                           _( "Press [<color_yellow>%s</color>] to view and edit keybindings." ),
                           s.ctxt.get_desc( "HELP_KEYBINDINGS" ) ) );
}

void refresh_construction_info( construction_menu_state &s )
{
    static int lang_version = ::detail::get_current_language_version();
    if( !s.update_info && lang_version == ::detail::get_current_language_version() ) {
        return;
    }
    s.update_info = false;
    lang_version = ::detail::get_current_language_version();

    build_construction_notes( s );
    ccb::internal::crafting_split::build_construction_info_buffer(
        s.w_height, s.notes, s.constructs, s.select, s.filter_mode, s.player_character,
        s.total_inv, s.available_window_width, s.color_stage, s.available_buffer_height,
        s.current_construct_breakpoint, s.construct_buffer_breakpoints,
        s.full_construct_buffer, s.total_project_breakpoints );
}

void refresh_construction_preview( construction_menu_state &s )
{
    if( s.select >= 0 && static_cast<size_t>( s.select ) < s.constructs.size() &&
        s.con_preview_group == s.constructs[s.select] ) {
        return;
    }
    s.con_preview_group = ( s.select >= 0 && static_cast<size_t>( s.select ) < s.constructs.size() )
                          ? s.constructs[s.select] : construction_group_str_id::NULL_ID();
    if( s.con_preview_group.is_null() ) {
        s.con_preview.clear();
    } else {
        s.con_preview = ccb::internal::crafting_split::valid_constructions_near_player(
        { s.con_preview_group }, s.total_inv, s.player_character ).first;
    }
}

void handle_blueprint_confirm( construction_menu_state &s )
{
    const std::vector<construction> &list_constructions = get_constructions();
    for( int i = 0; i < static_cast<int>( list_constructions.size() ); ++i ) {
        if( s.constructs[s.select] == list_constructions[i].group ) {
            s.ret = construction_id( i );
            break;
        }
    }
    s.exit = true;
}

void handle_construction_confirm( construction_menu_state &s )
{
    if( s.constructs.empty() || s.select >= static_cast<int>( s.constructs.size() ) ) {
        return;
    }
    if( s.blueprint ) {
        handle_blueprint_confirm( s );
        return;
    }
    if( !ccb::internal::crafting_split::player_can_build(
            s.player_character, s.total_inv, s.constructs[s.select] ) ) {
        ccb::legacy_frontends::menus::notify_popup(
            "construction::cannot_build", _( "You can't build that!" ), 0, true );
        s.update_info = true;
        return;
    }
    if( s.constructs[s.select] != construction_group_deconstruct_simple_furniture &&
        !ccb::internal::crafting_split::player_can_see_to_build(
            s.player_character, s.constructs[s.select] ) ) {
        add_msg( m_info, _( "It is too dark to construct right now." ) );
        s.exit = true;
        return;
    }
    if( !ccb::legacy_frontends::menus::run_with_interactive_choices(
    g->runtime(), [&]() {
    return g->warn_player_maybe_anger_local_faction( true );
    } ) ) {
        return;
    }
    s.draw_preview.reset();
    s.restore_view.reset();
    s.restore_ui.reset();
    s.ui.reset();
    s.quality_cache.reset();
    place_construction( { s.constructs[s.select] } );
    uistate.last_construction = s.constructs[s.select];
    s.exit = true;
}

void handle_construction_action( construction_menu_state &s, const std::string &action )
{
    const int recmax = static_cast<int>( s.constructs.size() );
    const int scroll_rate = recmax > 20 ? 10 : 3;
    s.blink = ( action == "TIMEOUT" ) ? !s.blink : true;

    if( action == "FILTER" ) {
        if( const std::optional<std::string> result =
                ccb::legacy_frontends::menus::prompt_text_imgui(
                    "construction::filter", 50,
                    s.tabindex == s.tabcount - 1 ? s.filter : std::string(),
                    _( "Search" ), _( "Filter" ), "construction" ) ) {
            s.filter = *result;
            uistate.construction_filter = s.filter;
            s.update_info = true;
            s.update_cat = true;
            s.tabindex = s.tabcount - 1;
        }
    } else if( action == "RESET_FILTER" ) {
        if( s.tabindex == s.tabcount - 1 && !s.filter.empty() ) {
            s.filter.clear();
            uistate.construction_filter.clear();
            s.update_info = true;
            s.update_cat = true;
        }
    } else if( navigate_ui_list( action, s.select, scroll_rate, recmax, true ) ) {
        s.update_info = true;
    } else if( action == "LEFT" || action == "PREV_TAB" || action == "RIGHT" ||
               action == "NEXT_TAB" ) {
        s.update_info = true;
        s.update_cat = true;
        s.tabindex = inc_clamp_wrap( s.tabindex, action == "RIGHT" ||
                                     action == "NEXT_TAB", s.tabcount );
    } else if( action == "SCROLL_STAGE_UP" || action == "SCROLL_STAGE_DOWN" ) {
        s.current_construct_breakpoint = inc_clamp( s.current_construct_breakpoint,
                                         action == "SCROLL_STAGE_DOWN",
                                         s.total_project_breakpoints - 1 );
    } else if( action == "QUIT" ) {
        s.exit = true;
    } else if( action == "TOGGLE_UNAVAILABLE_CONSTRUCTIONS" ) {
        s.update_info = true;
        s.update_cat = true;
        s.filter_mode = ( s.filter_mode + 1 ) % 3;
        s.offset = 0;
        ccb::internal::crafting_split::load_available_constructions(
            s.player_character, s.available, s.cat_available, s.filter_mode );
        g->invalidate_main_ui_adaptor();
    } else if( action == "LIST_QUALITY_ITEMS" ) {
        if( !s.constructs.empty() && s.select < static_cast<int>( s.constructs.size() ) ) {
            show_construction_quality_providers( s.constructs[s.select], s.total_inv,
                                                 s.player_character );
        }
    } else if( action == "CONFIRM" ) {
        handle_construction_confirm( s );
    }
}

void draw_construction_details_panel( construction_menu_state &s )
{
    if( s.select >= static_cast<int>( s.constructs.size() ) ) {
        s.select = 0;
    }
    const construction_group_str_id &current_group = s.constructs[s.select];
    trim_and_print( s.w_con, point( s.pos_x, 1 ), s.available_window_width,
                    c_white, current_group->name() );

    if( s.current_construct_breakpoint > 0 ) {
        trim_and_print( s.w_con, point( s.pos_x, 2 ), s.available_window_width, c_white,
                        _( "Press [<color_yellow>%s</color>] to show previous stage(s)." ),
                        s.ctxt.get_desc( "SCROLL_STAGE_UP" ) );
    }
    if( static_cast<size_t>( s.construct_buffer_breakpoints[s.current_construct_breakpoint] ) +
        s.available_buffer_height < s.full_construct_buffer.size() ) {
        trim_and_print( s.w_con, point( s.pos_x,
                                        s.w_height - 2 - static_cast<int>( s.notes.size() ) ),
                        s.available_window_width, c_white,
                        _( "Press [<color_yellow>%s</color>] to show next stage(s)." ),
                        s.ctxt.get_desc( "SCROLL_STAGE_DOWN" ) );
    }
    int ypos = 3;
    nc_color stored_color = s.color_stage;
    for( size_t i = static_cast<size_t>(
                        s.construct_buffer_breakpoints[s.current_construct_breakpoint] );
         i < s.full_construct_buffer.size(); i++ ) {
        if( ypos > s.available_buffer_height + 3 ) {
            break;
        }
        print_colored_text( s.w_con, point( s.w_list_width + s.w_list_x0 + 2, ypos++ ),
                            stored_color, s.color_stage, s.full_construct_buffer[i] );
    }
}

} // namespace

void draw_single_construction_preview( const tripoint_bub_ms &loc, const construction &con,
                                       const bool blink_preview )
{
    const std::string &post_id = con.post_terrain;
    if( post_id.empty() ) {
        if( is_draw_tiles_mode() ) {
            g->draw_highlight( loc );
        } else {
            map &here = get_map();
            map_draw_ui::drawsq( here, game_windows( *g ).w_terrain, loc,
                                 drawsq_params().highlight( true )
                                 .show_items( true ) );
        }
        return;
    }
    if( con.post_is_furniture ) {
        draw_furniture_preview( loc, post_id, blink_preview );
    } else {
        draw_terrain_preview( loc, post_id, blink_preview );
    }
}

void show_construction_quality_providers( const construction_group_str_id &group,
        const temp_crafting_inventory &inv, const Character &you )
{
    std::vector<std::string> labels;
    std::vector<std::vector<quality_requirement>> groups;
    collect_construction_quality_groups( group, labels, groups );

    if( groups.empty() ) {
        popup( _( "This construction needs no tool qualities." ) );
        return;
    }
    if( groups.size() == 1 ) {
        show_quality_providers( groups.front(), inv, you );
        return;
    }
    uilist menu;
    menu.settext( _( "Tool qualities needed by this construction:" ) );
    for( size_t i = 0; i < labels.size(); ++i ) {
        menu.addentry( static_cast<int>( i ), true, MENU_AUTOASSIGN, labels[i] );
    }
    while( true ) {
        menu.query();
        if( menu.ret < 0 || menu.ret >= static_cast<int>( groups.size() ) ) {
            return;
        }
        show_quality_providers( groups[menu.ret], inv, you );
    }
}

void resize_construction_menu( ui_adaptor &ui, construction_menu_state &s )
{
    const int left_panel_width = panel_manager::get_manager().get_width_left();
    const int right_panel_width = panel_manager::get_manager().get_width_right();
    const int reserve_tile_height = 5;
#if defined(TILES)
    const window_dimensions ter_dims = get_window_dimensions( game_windows( *g ).w_terrain );
    const window_dimensions norm_dims = get_window_dimensions( catacurses::stdscr );
    const int tile_height = g->is_tileset_isometric()
                            ? ter_dims.scaled_font_size.x / 2 : ter_dims.scaled_font_size.y;
    const int tile_extra_height = use_tiles
                                  ? tilecontext->get_max_tile_extent().p_max.y * get_scaling_factor()
                                  - tile_height
                                  : 0;
    const int reserve_height = ( ( reserve_tile_height
                                   + ( tile_extra_height + tile_height - 1 ) / tile_height )
                                 * tile_height + norm_dims.scaled_font_size.y - 1 )
                               / norm_dims.scaled_font_size.y;
#else
    const int reserve_height = reserve_tile_height;
#endif

    s.w_height = TERMY - reserve_height;
    if( static_cast<int>( s.available.size() ) + 2 < s.w_height ) {
        s.w_height = s.available.size() + 2;
    }
    if( s.w_height < FULL_SCREEN_HEIGHT ) {
        s.w_height = FULL_SCREEN_HEIGHT;
    }
    if( s.w_height + reserve_height > TERMY ) {
        s.w_height = std::max( TERMY, FULL_SCREEN_HEIGHT );
    }
    const int w_y0 = TERMY - s.w_height;

    s.w_width = TERMX - left_panel_width - right_panel_width;
    int w_x0 = left_panel_width;
    if( s.w_width < FULL_SCREEN_WIDTH ) {
        s.w_width = std::max( TERMX, FULL_SCREEN_WIDTH );
        w_x0 = 0;
    }
    s.w_con = catacurses::newwin( s.w_height, s.w_width, point( w_x0, w_y0 ) );

#if defined(TILES)
    const point visible_center(
        ter_dims.window_size_pixel.x / 2,
        ( norm_dims.scaled_font_size.y * w_y0
          + ( tile_extra_height + tile_height - 1 ) / tile_height * tile_height ) / 2 );
    const point_bub_ms target = cata_tiles::screen_to_player(
                                    visible_center,
                                    ter_dims.scaled_font_size, ter_dims.window_size_pixel,
                                    s.player_character.pos_bub().xy(), g->is_tileset_isometric() );
    s.player_character.mind().view_offset = tripoint_rel_ms( s.player_character.pos_bub().xy() - target,
                                            0 );
#else
    s.player_character.mind().view_offset = tripoint_rel_ms( 0, ( s.w_height + 1 ) / 2, 0 );
#endif
    g->invalidate_main_ui_adaptor();

    s.w_list_width = static_cast<int>( .375 * s.w_width );
    s.w_list_height = s.w_height - 4;
    s.w_list = catacurses::newwin( s.w_list_height, s.w_list_width,
                                   point( w_x0 + s.w_list_x0, w_y0 + 3 ) );

    s.pos_x = s.w_list_width + s.w_list_x0 + 2;
    s.available_window_width = s.w_width - s.pos_x - 1;

    ccb::internal::crafting_split::build_construction_info_buffer(
        s.w_height, s.notes, s.constructs, s.select, s.filter_mode, s.player_character,
        s.total_inv, s.available_window_width, s.color_stage, s.available_buffer_height,
        s.current_construct_breakpoint, s.construct_buffer_breakpoints,
        s.full_construct_buffer, s.total_project_breakpoints );

    ui.position_from_window( s.w_con );
}

void redraw_construction_menu( ui_adaptor &ui, construction_menu_state &s )
{
    draw_grid( s.w_con, s.w_list_width + s.w_list_x0 );

    mvwhline( s.w_con, point::south_east, BORDER_COLOR, ' ', s.w_list_width );
    werase( s.w_list );
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    mvwprintz( s.w_con, point( 1, 1 ), c_yellow, "<< %s >>", s.construct_cat[s.tabindex].name() );
    calcStartPos( s.offset, s.select, s.w_list_height, s.constructs.size() );
    for( size_t i = 0; static_cast<int>( i ) < s.w_list_height &&
         ( i + s.offset ) < s.constructs.size(); i++ ) {
        const int current = i + s.offset;
        const construction_group_str_id &group = s.constructs[current];
        const bool highlight = current == s.select;
        const point print_from( 0, i );
        if( highlight ) {
            ui.set_cursor( s.w_list, print_from );
        }
        trim_and_print( s.w_list, print_from, s.w_list_width,
                        construction_color( group, highlight ), group->name() );
    }

    mvwrectf( s.w_con, point( s.pos_x, 1 ), BORDER_COLOR, ' ', s.available_window_width,
              s.w_height - 2 );

    for( size_t i = 0; i < s.notes.size(); ++i ) {
        trim_and_print( s.w_con, point( s.pos_x,
                                        s.w_height - 1 - static_cast<int>( s.notes.size() ) + static_cast<int>( i ) ),
                        s.available_window_width, c_white, s.notes[i] );
    }

    if( !s.constructs.empty() ) {
        draw_construction_details_panel( s );
    }

    draw_scrollbar( s.w_con, s.select, s.w_list_height, s.constructs.size(), point( 0, 3 ) );
    wnoutrefresh( s.w_con );
    wnoutrefresh( s.w_list );
}

void run_construction_menu_loop( construction_menu_state &s )
{
    auto last_blink_tp = std::chrono::steady_clock::now();
    do {
        if( s.update_cat ) {
            update_construction_categories( s );
        }
        s.isnew = false;
        refresh_construction_info( s );
        refresh_construction_preview( s );

        g->invalidate_main_ui_adaptor();
        ui_manager::redraw();

        const bool camera_animating = ccb::legacy_frontends::has_gliding_or_shake_anim_bridge();
        if( camera_animating ) {
            const int blink_ms = get_option<int>( "BLINK_SPEED" );
#if defined(TILES)
            const int anim_wait = std::max( 1, ccb::frame_clock::next_frame_wait_ms() );
#else
            const int anim_wait = 16;
#endif
            const int elapsed_ms = static_cast<int>(
                                       std::chrono::duration_cast<std::chrono::milliseconds>(
                                           std::chrono::steady_clock::now() - last_blink_tp ).count() );
            const int wait_ms = std::min( anim_wait, std::max( 1, blink_ms - elapsed_ms ) );
            const std::string &action = s.ctxt.handle_input( wait_ms );
            const auto now_tp = std::chrono::steady_clock::now();
            if( action == "TIMEOUT" ) {
                const int after_ms = static_cast<int>(
                                         std::chrono::duration_cast<std::chrono::milliseconds>(
                                             now_tp - last_blink_tp ).count() );
                if( after_ms < blink_ms ) {
                    continue;
                }
            }
            last_blink_tp = now_tp;
            handle_construction_action( s, action );
        } else {
#if defined(TILES)
            ccb::frame_clock::instance().reset_anim_pacing();
#endif
            const std::string &action = s.ctxt.handle_input();
            last_blink_tp = std::chrono::steady_clock::now();
            handle_construction_action( s, action );
        }
    } while( !s.exit );
}

} // namespace ccb::legacy_frontends::menus::construction_detail
