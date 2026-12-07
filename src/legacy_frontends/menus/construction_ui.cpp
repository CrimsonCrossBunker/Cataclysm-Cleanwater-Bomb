#include "domains/crafting/construction.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/character_action_guard.h"
#include "avatar.h"
#include "domains/crafting/build_reqs.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction_category.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/finite_water.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/map_draw_ui.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/uilist.h"
#include "domains/items/item_group.h"
#include "domains/items/iteminfo_query.h"
#include "domains/iuse/iuse.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"

#if defined(TILES)
    #include "domains/systems/cached_options.h"    // for use_tiles
    #include "legacy_frontends/sdl/cata_tiles.h"        // for cata_tiles
    #include "domains/map/cuboid_rectangle.h"  // for half_open_rectangle
    #include "legacy_frontends/curses/cursesport.h"        // for get_scaling_factor (??)
    #include "legacy_frontends/sdl/sdltiles.h"          // for tilecontext
#endif

#include "domains/crafting/crafting_internal.h"

static const construction_category_id construction_category_ALL( "ALL" );
static const construction_category_id construction_category_FILTER( "FILTER" );
static const construction_group_str_id
construction_group_deconstruct_simple_furniture( "deconstruct_simple_furniture" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

using ccb::internal::crafting_split::build_construction_info_buffer;
using ccb::internal::crafting_split::can_construct;
using ccb::internal::crafting_split::finish_place_construction;
using ccb::internal::crafting_split::load_available_constructions;
using ccb::internal::crafting_split::player_can_build;
using ccb::internal::crafting_split::player_can_build_valid_constructions;
using ccb::internal::crafting_split::player_can_see_to_build;
using ccb::internal::crafting_split::valid_constructions_near_player;

namespace
{

std::optional<construction_id> construction_menu_headless_choose(
    const std::vector<construction_group_str_id> &available, const bool blueprint )
{
    if( !ccb::legacy_frontends::menus::is_prompt_headless() ) {
        return std::nullopt;
    }
    avatar &player_character = get_avatar();
    const temp_crafting_inventory &total_inv = player_character.crafting_inventory();
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.reserve( available.size() );
    for( size_t i = 0; i < available.size(); ++i ) {
        const bool enabled = blueprint || player_can_build( player_character, total_inv, available[i] );
        options.emplace_back(
            static_cast<int>( i ),
            available[i].str(),
            available[i]->name(),
            enabled );
    }
    const std::optional<int> chosen =
        ccb::legacy_frontends::menus::try_choose_headless_menu(
            "construction::menu",
            blueprint ? _( "Choose blueprint" ) : _( "Construct" ),
            options,
            true, false, true );
    if( !chosen.has_value() || *chosen < 0 ||
        static_cast<size_t>( *chosen ) >= available.size() ) {
        return construction_id( -1 );
    }
    const construction_group_str_id &selected_group = available[static_cast<size_t>( *chosen )];
    if( blueprint ) {
        const std::vector<construction> &list_constructions = get_constructions();
        for( int i = 0; i < static_cast<int>( list_constructions.size() ); ++i ) {
            if( selected_group == list_constructions[i].group ) {
                return construction_id( i );
            }
        }
        return construction_id( -1 );
    }
    if( selected_group != construction_group_deconstruct_simple_furniture &&
        !player_can_see_to_build( player_character, selected_group ) ) {
        add_msg( m_info, _( "It is too dark to construct right now." ) );
        return construction_id( -1 );
    }
    if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return g->warn_player_maybe_anger_local_faction( true );
    } ) ) {
        place_construction( { selected_group } );
        uistate.last_construction = selected_group;
    }
    return construction_id( -1 );
}

} // namespace

static void draw_grid( const catacurses::window &w, const int list_width )
{
    draw_border( w );
    mvwprintz( w, point( 2, 0 ), c_light_red, _( " Construction " ) );

    wattron( w, c_light_gray );

    // draw internal lines
    mvwvline( w, point( list_width, 1 ), LINE_XOXO, getmaxy( w ) - 2 );
    mvwhline( w, point( 1, 2 ), LINE_OXOX, list_width );
    // draw intersections
    mvwaddch( w, point( list_width, 0 ), LINE_OXXX );
    mvwaddch( w, point( list_width, getmaxy( w ) - 1 ), LINE_XXOX );
    mvwaddch( w, point( 0, 2 ), LINE_XXXO );
    mvwaddch( w, point( list_width, 2 ), LINE_XOXX );

    wattroff( w, c_light_gray );

    wnoutrefresh( w );
}

static nc_color construction_color( const construction_group_str_id &group, bool highlight )
{
    nc_color col = c_dark_gray;
    Character &player_character = get_player_character();
    if( player_character.has_trait( trait_DEBUG_HS ) ) {
        col = c_white;
    } else {
        std::vector<const construction *> cons = player_can_build_valid_constructions( player_character,
            player_character.crafting_inventory(), group );
        if( !cons.empty() ) {
            col = c_white;
            for( const auto &pr : cons.front()->required_skills ) {
                int s_lvl = player_character.get_skill_level( pr.first );
                if( s_lvl < pr.second ) {
                    col = c_red;
                } else if( s_lvl < pr.second * 1.25 ) {
                    col = c_light_blue;
                }
            }
        }
    }
    return highlight ? hilite( col ) : col;
}

static shared_ptr_fast<game::draw_callback_t> construction_preview_callback(
    const std::map<tripoint_bub_ms, const construction *> &valid,
    const std::optional<tripoint_bub_ms> &mouse_pos, const bool &blink )
{
    return make_shared_fast<game::draw_callback_t>( [&]() {
        map &here = get_map();
        // Draw construction result preview on valid squares
        for( const auto &elem : valid ) {
            const tripoint_bub_ms &loc = elem.first;
            const construction &con = *elem.second;
            const std::string &post_id = con.post_terrain;
            const bool preview = !mouse_pos.has_value() || mouse_pos.value() == loc;
            if( !post_id.empty() ) {
                if( con.post_is_furniture ) {
                    if( is_draw_tiles_mode() ) {
                        if( blink && preview ) {
                            g->draw_furniture_override( loc, furn_str_id( post_id ) );
                        }
                        g->draw_highlight( loc );
                    } else {
                        map_draw_ui::drawsq( here, game_windows( *g ).w_terrain, loc,
                                             drawsq_params().highlight( true )
                                             .show_items( true )
                                             .furniture_override( blink && preview
                                                     ? furn_str_id( post_id )
                                                     : furn_str_id::NULL_ID() ) );
                    }
                } else {
                    if( is_draw_tiles_mode() ) {
                        if( blink && preview ) {
                            g->draw_terrain_override( loc, ter_str_id( post_id ) );
                        }
                        g->draw_highlight( loc );
                    } else {
                        map_draw_ui::drawsq( here, game_windows( *g ).w_terrain, loc,
                                             drawsq_params().highlight( true )
                                             .show_items( true )
                                             .terrain_override( blink && preview
                                                                ? ter_str_id( post_id )
                                                                : ter_str_id::NULL_ID() ) );
                    }
                }
            } else {
                if( is_draw_tiles_mode() ) {
                    g->draw_highlight( loc );
                } else {
                    map_draw_ui::drawsq( here, game_windows( *g ).w_terrain, loc,
                                         drawsq_params().highlight( true )
                                         .show_items( true ) );
                }
            }
        }
    } );
}

construction_id construction_menu( const bool blueprint )
{
    // filter_mode: 0 = all, 1 = ready (skills & materials satisfied, but location not satisfied),
    // 2 = buildable here (skills & materials satisfied and location satisfied)
    static int filter_mode = 0;
    // only display constructions the player can theoretically perform
    std::vector<construction_group_str_id> available;
    std::map<construction_category_id, std::vector<construction_group_str_id>> cat_available;
    load_available_constructions( get_avatar(), available, cat_available, filter_mode );

    if( available.empty() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "construction::menu_empty",
            _( "You can not construct anything here." ), 0, true );
        return construction_id( -1 );
    }

    if( const std::optional<construction_id> headless_ret =
            construction_menu_headless_choose( available, blueprint ) ) {
        return *headless_ret;
    }
    int w_height = 0;
    int w_width = 0;
    catacurses::window w_con;

    int w_list_width = 0;
    int w_list_height = 0;
    const int w_list_x0 = 1;
    catacurses::window w_list;

    std::vector<std::string> notes;
    int pos_x = 0;
    int available_window_width = 0;
    int available_buffer_height = 0;

    construction_id ret( -1 );

    bool update_info = true;
    bool update_cat = true;
    bool isnew = true;
    int tabindex = 0;
    int select = 0;
    int offset = 0;
    bool exit = false;
    construction_category_id category_id;
    std::vector<construction_group_str_id> constructs;
    //storage for the color text so it can be scrolled
    std::vector< std::vector < std::string > > construct_buffers;
    std::vector<std::string> full_construct_buffer;
    std::vector<int> construct_buffer_breakpoints;
    int total_project_breakpoints = 0;
    int current_construct_breakpoint = 0;
    avatar &player_character = get_avatar();
    const temp_crafting_inventory &total_inv = player_character.crafting_inventory();

    input_context ctxt( "CONSTRUCTION" );
    auto quality_cache = std::make_unique<scoped_provider_quality_cache>( total_inv );
    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "SCROLL_STAGE_UP" );
    ctxt.register_action( "SCROLL_STAGE_DOWN" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "TOGGLE_UNAVAILABLE_CONSTRUCTIONS" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "FILTER" );
    ctxt.register_action( "RESET_FILTER" );
    ctxt.set_timeout( get_option<int>( "BLINK_SPEED" ) );

    const std::vector<construction_category> &construct_cat = construction_categories::get_all();
    const int tabcount = static_cast<int>( construction_category::count() );

    std::string filter;

    const nc_color color_stage = c_white;
    ui_adaptor ui;

    std::unique_ptr<on_out_of_scope> restore_ui = std::make_unique<on_out_of_scope>( []() {
#if defined( TILES )
        tilecontext->set_disable_occlusion( false );
#endif
        // always needs to restore view
        g->invalidate_main_ui_adaptor();
    } );
#if defined( TILES )
    tilecontext->set_disable_occlusion( true );
    g->invalidate_main_ui_adaptor();
#endif
    std::unique_ptr<restore_on_out_of_scope<tripoint_rel_ms>> restore_view =
        std::make_unique<restore_on_out_of_scope<tripoint_rel_ms>>( player_character.mind().view_offset );

    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        const int left_panel_width = panel_manager::get_manager().get_width_left();
        const int right_panel_width = panel_manager::get_manager().get_width_right();

        // 3 tiles of valid construction locations around the player character,
        // plus 2 tiles of padding.
        const int reserve_tile_height = 5;
#if defined( TILES )
        const window_dimensions ter_dims = get_window_dimensions( game_windows( *g ).w_terrain );
        const window_dimensions norm_dims = get_window_dimensions( catacurses::stdscr );
        const int tile_height = g->is_tileset_isometric()
                                ? ter_dims.scaled_font_size.x / 2 : ter_dims.scaled_font_size.y;
        const int tile_extra_height = use_tiles
                                      ? tilecontext->get_max_tile_extent().p_max.y * get_scaling_factor()
                                      - tile_height
                                      : 0;
        // desired number of reserved lines from the construction menu.
        const int reserve_height = ( ( reserve_tile_height
                                       // reserve the minimum number of full tiles that makes the
                                       // extra tile height visible.
                                       + ( tile_extra_height + tile_height - 1 ) / tile_height )
                                     // reserve the minimum number of construction menu lines that
                                     // makes the reserved tiles visible.
                                     * tile_height + norm_dims.scaled_font_size.y - 1 )
                                   / norm_dims.scaled_font_size.y;
#else
        // desired number of reserved lines from the construction menu.
        const int reserve_height = reserve_tile_height;
#endif

        w_height = TERMY - reserve_height;
        // reduce height to match content
        if( static_cast<int>( available.size() ) + 2 < w_height ) {
            w_height = available.size() + 2;
        }
        // but no lower than FULL_SCREEN_HEIGHT
        if( w_height < FULL_SCREEN_HEIGHT ) {
            w_height = FULL_SCREEN_HEIGHT;
        }
        // if there is no enough space for main UI, hide it
        if( w_height + reserve_height > TERMY ) {
            w_height = std::max( TERMY, FULL_SCREEN_HEIGHT );
        }
        // number of normal lines for main UI (may be larger than reserve_height)
        const int w_y0 = TERMY - w_height;

        // keep side panel visible
        w_width = TERMX - left_panel_width - right_panel_width;
        int w_x0 = left_panel_width;
        // unless width is too small
        if( w_width < FULL_SCREEN_WIDTH ) {
            w_width = std::max( TERMX, FULL_SCREEN_WIDTH );
            w_x0 = 0;
        }

        w_con = catacurses::newwin( w_height, w_width, point( w_x0, w_y0 ) );

        // center player tile in the visible part of main UI
#if defined( TILES )
        const point visible_center(
            ter_dims.window_size_pixel.x / 2,
            ( norm_dims.scaled_font_size.y * w_y0
              // shift up to reveal the full height of the topmost tile
              + ( tile_extra_height + tile_height - 1 ) / tile_height * tile_height ) / 2 );
        const point_bub_ms target = cata_tiles::screen_to_player(
                                        visible_center,
                                        ter_dims.scaled_font_size, ter_dims.window_size_pixel,
                                        player_character.pos_bub().xy(), g->is_tileset_isometric() );
        player_character.mind().view_offset = tripoint_rel_ms( player_character.pos_bub().xy() - target, 0 );
#else
        player_character.mind().view_offset = tripoint_rel_ms( 0, ( w_height + 1 ) / 2, 0 );
#endif
        g->invalidate_main_ui_adaptor();

        w_list_width = static_cast<int>( .375 * w_width );
        w_list_height = w_height - 4;
        w_list = catacurses::newwin( w_list_height, w_list_width,
                                     point( w_x0 + w_list_x0, w_y0 + 3 ) );

        pos_x = w_list_width + w_list_x0 + 2;
        available_window_width = w_width - pos_x - 1;

        build_construction_info_buffer(
            w_height, notes, constructs, select, filter_mode, player_character,
            total_inv, available_window_width, color_stage, available_buffer_height,
            current_construct_breakpoint, construct_buffer_breakpoints,
            full_construct_buffer, total_project_breakpoints );

        ui.position_from_window( w_con );
    } );
    ui.mark_resize();

    ui.on_redraw( [&]( ui_adaptor & ui ) {
        draw_grid( w_con, w_list_width + w_list_x0 );

        // Erase existing tab selection & list of constructions
        mvwhline( w_con, point::south_east, BORDER_COLOR, ' ', w_list_width );
        werase( w_list );
        // Print new tab listing
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w_con, point( 1, 1 ), c_yellow, "<< %s >>", construct_cat[tabindex].name() );
        // Determine where in the master list to start printing
        calcStartPos( offset, select, w_list_height, constructs.size() );
        // Print the constructions between offset and max (or how many will fit)
        for( size_t i = 0; static_cast<int>( i ) < w_list_height &&
             ( i + offset ) < constructs.size(); i++ ) {
            int current = i + offset;
            const construction_group_str_id &group = constructs[current];
            bool highlight = current == select;
            const point print_from( 0, i );
            if( highlight ) {
                ui.set_cursor( w_list, print_from );
            }
            trim_and_print( w_list, print_from, w_list_width,
                            construction_color( group, highlight ), group->name() );
        }

        // Clear out lines for tools & materials
        mvwrectf( w_con, point( pos_x, 1 ), BORDER_COLOR, ' ', available_window_width, w_height - 2 );

        // print the hotkeys regardless of if there are constructions
        for( size_t i = 0; i < notes.size(); ++i ) {
            trim_and_print( w_con, point( pos_x,
                                          w_height - 1 - static_cast<int>( notes.size() ) + static_cast<int>( i ) ),
                            available_window_width, c_white, notes[i] );
        }

        if( !constructs.empty() ) {
            if( select >= static_cast<int>( constructs.size() ) ) {
                select = 0;
            }
            const construction_group_str_id &current_group = constructs[select];
            // Print construction name
            trim_and_print( w_con, point( pos_x, 1 ), available_window_width, c_white, current_group->name() );

            if( current_construct_breakpoint > 0 ) {
                // Print previous stage indicator if breakpoint is past the beginning
                trim_and_print( w_con, point( pos_x, 2 ), available_window_width, c_white,
                                _( "Press [<color_yellow>%s</color>] to show previous stage(s)." ),
                                ctxt.get_desc( "SCROLL_STAGE_UP" ) );
            }
            if( static_cast<size_t>( construct_buffer_breakpoints[current_construct_breakpoint] ) +
                available_buffer_height < full_construct_buffer.size() ) {
                // Print next stage indicator if more breakpoints are remaining after screen height
                trim_and_print( w_con, point( pos_x, w_height - 2 - static_cast<int>( notes.size() ) ),
                                available_window_width, c_white,
                                _( "Press [<color_yellow>%s</color>] to show next stage(s)." ),
                                ctxt.get_desc( "SCROLL_STAGE_DOWN" ) );
            }
            // Leave room for above/below indicators
            int ypos = 3;
            nc_color stored_color = color_stage;
            for( size_t i = static_cast<size_t>( construct_buffer_breakpoints[current_construct_breakpoint] );
                 i < full_construct_buffer.size(); i++ ) {
                //the value of 3 is from leaving room at the top of window
                if( ypos > available_buffer_height + 3 ) {
                    break;
                }
                print_colored_text( w_con, point( w_list_width + w_list_x0 + 2, ypos++ ), stored_color, color_stage,
                                    full_construct_buffer[i] );
            }
        }

        draw_scrollbar( w_con, select, w_list_height, constructs.size(), point( 0, 3 ) );
        wnoutrefresh( w_con );

        wnoutrefresh( w_list );
    } );

    construction_group_str_id con_preview_group = construction_group_str_id::NULL_ID();
    std::map<tripoint_bub_ms, const construction *> con_preview;
    const std::optional<tripoint_bub_ms> mouse_pos; // dummy
    bool blink = true;
    shared_ptr_fast<game::draw_callback_t> draw_preview = construction_preview_callback(
            con_preview, mouse_pos, blink );
    g->add_draw_callback( draw_preview );

    do {
        if( update_cat ) {
            update_cat = false;
            construction_group_str_id last_construction = construction_group_str_id::NULL_ID();
            if( isnew ) {
                filter = uistate.construction_filter;
                filter.clear();
                tabindex = uistate.construction_tab.is_valid()
                           ? uistate.construction_tab.id().to_i() : 0;
                if( uistate.last_construction.is_valid() ) {
                    last_construction = uistate.last_construction;
                }
            } else if( select >= 0 && static_cast<size_t>( select ) < constructs.size() ) {
                last_construction = constructs[select];
            } else {
                filter.clear();
            }
            category_id = construct_cat[tabindex].id;
            if( category_id == construction_category_ALL ) {
                constructs = available;
            } else if( category_id == construction_category_FILTER ) {
                constructs.clear();
                std::copy_if( available.begin(), available.end(),
                              std::back_inserter( constructs ),
                [&]( const construction_group_str_id & group ) {
                    return lcmatch( group->name(), filter );
                } );
            } else {
                constructs = cat_available[category_id];
            }
            select = 0;
            if( last_construction ) {
                const auto it = std::find( constructs.begin(), constructs.end(),
                                           last_construction );
                if( it != constructs.end() ) {
                    select = std::distance( constructs.begin(), it );
                }
            }
        }
        isnew = false;
        static int lang_version = detail::get_current_language_version();

        //lang check here is needed to redraw the menu when using "Toggle language to English" option
        if( update_info || lang_version != detail::get_current_language_version() ) {
            update_info = false;
            lang_version = detail::get_current_language_version();

            notes.clear();
            if( tabindex == tabcount - 1 && !filter.empty() ) {
                notes.push_back( string_format( _( "Press [<color_red>%s</color>] to clear filter." ),
                                                ctxt.get_desc( "RESET_FILTER" ) ) );
            }
            notes.push_back( string_format( _( "Press [<color_yellow>%s or %s</color>] to tab." ),
                                            ctxt.get_desc( "LEFT" ),
                                            ctxt.get_desc( "RIGHT" ) ) );
            notes.push_back( string_format( _( "Press [<color_yellow>%s</color>] to search." ),
                                            ctxt.get_desc( "FILTER" ) ) );
            // show the current filter mode in the notes area
            std::string mode_name;
            if( filter_mode == 0 ) {
                mode_name = _( "All" );
            } else if( filter_mode == 1 ) {
                mode_name = _( "Ready (missing location)" );
            } else {
                mode_name = _( "Buildable here" );
            }
            notes.push_back( string_format(
                                 _( "Filter: %s — Press [<color_yellow>%s</color>] to cycle." ),
                                 colorize( mode_name, c_light_green ),
                                 ctxt.get_desc( "TOGGLE_UNAVAILABLE_CONSTRUCTIONS" ) ) );
            notes.push_back( string_format(
                                 _( "Press [<color_yellow>%s</color>] to view and edit keybindings." ),
                                 ctxt.get_desc( "HELP_KEYBINDINGS" ) ) );

            build_construction_info_buffer(
                w_height, notes, constructs, select, filter_mode, player_character,
                total_inv, available_window_width, color_stage, available_buffer_height,
                current_construct_breakpoint, construct_buffer_breakpoints,
                full_construct_buffer, total_project_breakpoints );
        } // Finished updating

        if( select < 0 || static_cast<size_t>( select ) >= constructs.size()
            || con_preview_group != constructs[select] ) {
            con_preview_group = ( select >= 0 && static_cast<size_t>( select ) < constructs.size() )
                                ? constructs[select] : construction_group_str_id::NULL_ID();
            if( con_preview_group.is_null() ) {
                con_preview.clear();
            } else {
                con_preview = valid_constructions_near_player(
                { con_preview_group }, total_inv, player_character ).first;
            }
        }

        g->invalidate_main_ui_adaptor();
        ui_manager::redraw();

        const std::string action = ctxt.handle_input();
        const int recmax = static_cast<int>( constructs.size() );
        const int scroll_rate = recmax > 20 ? 10 : 3;
        if( action == "TIMEOUT" ) {
            blink = !blink;
        } else {
            blink = true;
        }
        if( action == "FILTER" ) {
            if( const std::optional<std::string> result =
                    ccb::legacy_frontends::menus::prompt_text_imgui(
                        "construction::filter", 50,
                        tabindex == tabcount - 1 ? filter : std::string(),
                        _( "Search" ), _( "Filter" ), "construction" ) ) {
                filter = *result;
                uistate.construction_filter = filter;
                update_info = true;
                update_cat = true;
                tabindex = tabcount - 1;
            }
        } else if( action == "RESET_FILTER" ) {
            if( tabindex == tabcount - 1 && !filter.empty() ) {
                filter.clear();
                uistate.construction_filter.clear();
                update_info = true;
                update_cat = true;
            }
        } else if( navigate_ui_list( action, select, scroll_rate, recmax, true ) ) {
            update_info = true;
        } else if( action == "LEFT" || action == "PREV_TAB" || action == "RIGHT" || action == "NEXT_TAB" ) {
            update_info = true;
            update_cat = true;
            tabindex = inc_clamp_wrap( tabindex, action == "RIGHT" || action == "NEXT_TAB", tabcount );
        } else if( action == "SCROLL_STAGE_UP" || action == "SCROLL_STAGE_DOWN" ) {
            current_construct_breakpoint = inc_clamp( current_construct_breakpoint,
                action == "SCROLL_STAGE_DOWN", total_project_breakpoints - 1 );
        } else if( action == "QUIT" ) {
            exit = true;
        } else if( action == "TOGGLE_UNAVAILABLE_CONSTRUCTIONS" ) {
            update_info = true;
            update_cat = true;
            // cycle through filter modes: 0 -> 1 -> 2 -> 0
            filter_mode = ( filter_mode + 1 ) % 3;
            offset = 0;
            load_available_constructions( player_character, available, cat_available, filter_mode );
            // force main UI to refresh so the notes update immediately
            g->invalidate_main_ui_adaptor();
        } else if( action == "CONFIRM" ) {
            if( constructs.empty() || select >= static_cast<int>( constructs.size() ) ) {
                // Nothing to be done here
                continue;
            }
            if( !blueprint ) {
                if( player_can_build( player_character, total_inv, constructs[select] ) ) {
                    if( constructs[select] != construction_group_deconstruct_simple_furniture &&
                        !player_can_see_to_build( player_character, constructs[select] ) ) {
                        add_msg( m_info, _( "It is too dark to construct right now." ) );
                    } else if( !ccb::legacy_frontends::menus::run_with_interactive_choices(
                        g->runtime(), [&]() {
                            return g->warn_player_maybe_anger_local_faction( true );
                        } ) ) {
                        continue; // player declined to mess with faction's stuff
                    } else {
                        draw_preview.reset();
                        restore_view.reset();
                        restore_ui.reset();
                        ui.reset();
                        quality_cache.reset();
                        place_construction( { constructs[select] } );
                        uistate.last_construction = constructs[select];
                    }
                    exit = true;
                } else {
                    ccb::legacy_frontends::menus::notify_popup(
                        "construction::cannot_build", _( "You can't build that!" ), 0, true );
                    update_info = true;
                }
            } else {
                // get the index of the overall constructions list from current_group
                const std::vector<construction> &list_constructions = get_constructions();
                for( int i = 0; i < static_cast<int>( list_constructions.size() ); ++i ) {
                    if( constructs[select] == list_constructions[i].group ) {
                        ret = construction_id( i );
                        break;
                    }
                }
                exit = true;
            }
        }
    } while( !exit );

    uistate.construction_tab = int_id<construction_category>( tabindex ).id();

    return ret;
}

void place_construction( std::vector<construction_group_str_id> const &groups )
{
    avatar &player_character = get_avatar();
    const temp_crafting_inventory &total_inv = player_character.crafting_inventory();

    std::pair<std::map<tripoint_bub_ms, const construction *>, std::vector<const construction * >>
    valid_pair = valid_constructions_near_player( groups, total_inv, player_character );
    std::map<tripoint_bub_ms, const construction *> &valid = valid_pair.first;
    std::vector<const construction *> &cons = valid_pair.second;

    bool blink = true;
    std::optional<tripoint_bub_ms> mouse_pos;

#if defined( TILES )
    on_out_of_scope reenable_occlusion( []() {
        tilecontext->set_disable_occlusion( false );
        g->invalidate_main_ui_adaptor();
    } );
    tilecontext->set_disable_occlusion( true );
    g->invalidate_main_ui_adaptor();
#endif

    shared_ptr_fast<game::draw_callback_t> draw_preview = construction_preview_callback(
            valid, mouse_pos, blink );
    g->add_draw_callback( draw_preview );

    const tripoint_bub_ms &loc = player_character.pos_bub();
    const std::optional<tripoint_bub_ms> pnt_ = choose_adjacent(
            loc, _( "Construct where?" ),
            /*allow_vertical=*/false, /*timeout=*/get_option<int>( "BLINK_SPEED" ),
    [&]( const input_context & ctxt, const std::string & action ) {
        if( action == "TIMEOUT" ) {
            blink = !blink;
        } else {
            blink = true;
        }
        if( action == "MOUSE_MOVE" ) {
            const std::optional<tripoint_bub_ms> mouse_pos_raw = ctxt.get_coordinates(
                    game_windows( *g ).w_terrain, g->ter_view_p.raw().xy(), true );
            if( mouse_pos_raw.has_value() && mouse_pos_raw->z() == loc.z()
                && mouse_pos_raw->x() >= loc.x() - 1 && mouse_pos_raw->x() <= loc.x() + 1
                && mouse_pos_raw->y() >= loc.y() - 1 && mouse_pos_raw->y() <= loc.y() + 1 ) {
                mouse_pos = *mouse_pos_raw;
            } else {
                mouse_pos = std::nullopt;
            }
        }
        g->invalidate_main_ui_adaptor();
        return std::pair<bool, std::optional<tripoint_bub_ms>>( false, std::nullopt );
    } );
    if( !pnt_ ) {
        return;
    }
    const tripoint_bub_ms &pnt = *pnt_;
    finish_place_construction( player_character, pnt, valid, cons );
}

namespace
{

[[maybe_unused]] int print_construction_time(
    const construction &c, const catacurses::window &w, const point &p,
    const int width, const nc_color col )
{
    std::string text = c.get_time_string( get_player_character() );
    return fold_and_print( w, p, width, col, text );
}

} // namespace
