#include "legacy_frontends/worldfactory_ui.h"
#include "legacy_frontends/menus/worldfactory_split_internal.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/android_ui_mode.h"
#include "domains/game/worldfactory.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

namespace
{

using ccb::legacy_frontends::menus::worldfactory_detail::get_opt_slider;
using ccb::legacy_frontends::menus::worldfactory_detail::prompt_world_name;

const std::string map_generation_id = "WORLD_MAP_GENERATION";

void reset_preset_options( WORLD *world )
{
    const std::string map_mode = world->WORLD_OPTIONS.at( map_generation_id ).getValue();
    world->WORLD_OPTIONS = get_options().get_world_defaults();
    world->WORLD_OPTIONS.at( map_generation_id ).setValue( map_mode );
}

struct worldgen_basic_state {
    worldgen_basic_state(
        worldfactory &wf_, WORLD *world_, catacurses::window w_confirmation_,
        ui_adaptor &ui_, const point &namebar_pos_, input_context &ctxt_ )
        : wf( wf_ ),
          world( world_ ),
          w_confirmation( std::move( w_confirmation_ ) ),
          ui( ui_ ),
          namebar_pos( namebar_pos_ ),
          ctxt( ctxt_ ) {}

    worldfactory &wf;
    WORLD *world;
    catacurses::window w_confirmation;
    ui_adaptor &ui;
    const point namebar_pos;
    input_context &ctxt;
    int win_height = 0;
    int content_height = 0;
    bool recalc_startpos = false;
    bool noname = false;
    bool custom_opts = false;
    std::map<int, inclusive_rectangle<point>> btn_map;
    std::map<int, inclusive_rectangle<point>> slider_inc_map;
    std::vector<option_slider_id> wg_sliders;
    std::vector<int> wg_slevels;
    std::vector<int> wg_slvl_default;
    std::string worldname;
    int sel_opt = 0;
    int top_opt = 0;
    int option_count = 1;
};

void draw_worldgen_basic_options( worldgen_basic_state &s, const int win_width, int &y,
                                  bool &all_options_drawn )
{
    const options_manager::cOpt &map_mode = s.world->WORLD_OPTIONS.at( map_generation_id );
    for( int i = s.top_opt == 0 ? 0 : s.top_opt - 1;
         i < s.option_count && y < s.content_height - 2; i++, y++ ) {
        const bool selected = i == s.sel_opt - 1;
        const bool is_map_mode = i == 0;
        const int slider_idx = i - 1;
        trim_and_print( s.w_confirmation, point( 3, y++ ), win_width, c_white,
                        is_map_mode ? map_mode.getMenuText() :
                        s.wg_sliders[slider_idx]->name().translated() );
        const std::string value = is_map_mode ? map_mode.getValueName() :
                                  get_opt_slider( win_width / 2 - 2, s.wg_slevels[slider_idx],
                                          s.wg_sliders[slider_idx]->count() - 1, selected, s.custom_opts );
        const int right_arrow = is_map_mode ? std::min( win_width, 4 + utf8_width( value ) ) :
                                2 + win_width / 2;
        trim_and_print( s.w_confirmation, point( 3, y ), right_arrow - 3,
                        selected ? hilite( c_white ) : c_white, value );
        if( selected || is_map_mode ) {
            const nc_color arrow_color = selected ? hilite( c_yellow ) : c_yellow;
            mvwputch( s.w_confirmation, point( 1, y ), arrow_color, '<' );
            mvwputch( s.w_confirmation, point( right_arrow, y ), arrow_color, '>' );
        }
        s.slider_inc_map.emplace( i * 2, inclusive_rectangle<point>( point( 1, y ), point( 1, y ) ) );
        s.slider_inc_map.emplace( i * 2 + 1,
                                  inclusive_rectangle<point>( point( right_arrow, y ), point( right_arrow, y ) ) );
        s.btn_map.emplace( 1 + i, inclusive_rectangle<point>(
                               point( 1, y - ( is_map_mode ? 1 : 0 ) ), point( right_arrow, y ) ) );
        if( !is_map_mode ) {
            mvwprintz( s.w_confirmation, point( 5 + win_width / 2, y ), c_white,
                       s.custom_opts ? _( "Custom" ) :
                       s.wg_sliders[slider_idx]->level_name( s.wg_slevels[slider_idx] ).translated() );
        }
        y++;
        if( i == s.option_count - 1 ) {
            all_options_drawn = true;
        }
    }
}

void draw_worldgen_basic_screen( worldgen_basic_state &s )
{
    s.slider_inc_map.clear();
    s.btn_map.clear();
    const int win_width = getmaxx( s.w_confirmation ) - 2;

    int start = s.top_opt == 0 ? 0 : ( 2 + ( s.top_opt - 1 ) * 3 );
    const int sel_y = s.sel_opt == 0 ? 0 :
                      ( s.sel_opt <= s.option_count ?
                        ( 2 + ( s.sel_opt - 1 ) * 3 ) : ( 2 + s.option_count * 3 ) );
    if( s.recalc_startpos ) {
        calcStartPos( start, sel_y, s.content_height, s.option_count * 3 + 4 );
    }
    s.top_opt = start < 2 ? 0 : start / 3 + 1;

    werase( s.w_confirmation );
    //~ Title text for the world creation menu.  The < and > characters decorate the border.
    draw_border( s.w_confirmation, BORDER_COLOR, _( "< Create World >" ), c_white );

    if( s.top_opt == 0 ) {
        mvwprintz( s.w_confirmation, point( 2, s.namebar_pos.y ), c_white, _( "World name:" ) );
        size_t name_txt_width = 0;
        if( s.noname ) {
            const std::string name_txt = _( "________NO NAME ENTERED!________" );
            name_txt_width = utf8_width( name_txt );
            mvwprintz( s.w_confirmation, s.namebar_pos,
                       s.sel_opt == 0 ? hilite( c_light_gray ) : c_light_gray, name_txt );
            wnoutrefresh( s.w_confirmation );
        } else {
            mvwprintz( s.w_confirmation, s.namebar_pos,
                       s.sel_opt == 0 ? hilite( c_pink ) : c_pink, s.worldname );
            name_txt_width = utf8_width( s.worldname );
        }
        s.btn_map.emplace( 0, inclusive_rectangle<point>(
                               s.namebar_pos, s.namebar_pos + point( name_txt_width, 0 ) ) );
    }

    int y = s.namebar_pos.y + ( s.top_opt == 0 ? 2 : 0 );
    bool all_options_drawn = false;
    draw_worldgen_basic_options( s, win_width, y, all_options_drawn );

    const auto get_clr = []( const nc_color & base, const bool hi ) {
        return hi ? hilite( base ) : base;
    };
    if( all_options_drawn && y <= s.content_height ) {
        int opt_num = s.option_count + 1;
        auto add_button = [&]( const char *action, const char *label, const int x ) {
            const bool hi = s.sel_opt == opt_num;
            const nc_color acc_clr = get_clr( c_yellow, hi );
            const nc_color acc_clr2 = get_clr( c_light_green, hi );
            const nc_color base_clr = get_clr( c_white, hi );
            const std::string btn_txt = string_format( "%s%s%s %s %s", colorize( "[", acc_clr ),
                                        colorize( s.ctxt.get_desc( action, 1U ), acc_clr2 ),
                                        colorize( "][", acc_clr ), label, colorize( "]", acc_clr ) );
            const point pos( x - utf8_width( btn_txt, true ) / 2, y );
            nc_color cur_clr = base_clr;
            print_colored_text( s.w_confirmation, pos, cur_clr, base_clr, btn_txt );
            s.btn_map.emplace( opt_num++,
                               inclusive_rectangle<point>( pos, pos + point( utf8_width( btn_txt, true ), 0 ) ) );
        };
        add_button( "FINALIZE", _( "Finish" ), win_width / 4 );
        add_button( "RESET", _( "Reset" ), win_width / 2 );
        add_button( "RANDOMIZE", _( "Randomize" ), win_width * 3 / 4 );
        y++;
    }

    scrollbar()
    .border_color( BORDER_COLOR )
    .offset_x( 0 )
    .offset_y( 1 )
    .content_size( s.option_count * 3 + 3 )
    .viewport_pos( s.top_opt * 3 )
    .viewport_size( s.content_height )
    .apply( s.w_confirmation );

    wattron( s.w_confirmation, BORDER_COLOR );
    mvwaddch( s.w_confirmation, point( 0, s.win_height - 10 ), LINE_XXXO );
    mvwhline( s.w_confirmation, point( 1, s.win_height - 10 ), LINE_OXOX, win_width - 2 );
    mvwaddch( s.w_confirmation, point( win_width - 1, s.win_height - 10 ), LINE_XOXX );
    wattroff( s.w_confirmation, BORDER_COLOR );

    std::string hint_txt = string_format(
                               _( "Press [<color_yellow>%s</color>] to pick a random name for your world.\n"
                                  "Navigate options with [<color_yellow>directional keys</color>] "
                                  "and confirm with [<color_yellow>%s</color>].\n"
                                  "Press [<color_yellow>%s</color>] to see additional control information." ),
                               s.ctxt.get_desc( "PICK_RANDOM_WORLDNAME", 1U ),
                               s.ctxt.get_desc( "CONFIRM", 1U ),
                               s.ctxt.get_desc( "HELP_KEYBINDINGS", 1U ) );
    if( s.sel_opt == 1 ) {
        hint_txt = s.world->WORLD_OPTIONS.at( map_generation_id ).getTooltip();
    } else if( !s.custom_opts && s.sel_opt > 1 && s.sel_opt <= s.option_count ) {
        hint_txt = s.wg_sliders[s.sel_opt - 2]->level_desc( s.wg_slevels[s.sel_opt - 2] ).translated();
    }
    y += fold_and_print( s.w_confirmation, point( 2, s.win_height - 9 ),
                         win_width - 1, c_light_gray, hint_txt ) + 1;

    nc_color dummy = c_light_gray;
    std::string sctxt = string_format( _( "[<color_yellow>%s</color>] - Advanced options" ),
                                       s.ctxt.get_desc( "ADVANCED_SETTINGS", 1U ) );
    mvwprintz( s.w_confirmation, point( 2, s.win_height - 4 ), c_light_gray, _( "Advanced settings:" ) );
    print_colored_text( s.w_confirmation, point( 2, s.win_height - 3 ), dummy, c_light_gray, sctxt );
    s.btn_map.emplace( s.option_count + 4, inclusive_rectangle<point>(
                           point( 2, s.win_height - 3 ), point( 2 + utf8_width( sctxt, true ), s.win_height - 3 ) ) );
    sctxt = string_format( _( "[<color_yellow>%s</color>] - Open mod manager" ),
                           s.ctxt.get_desc( "PICK_MODS", 1U ) );
    print_colored_text( s.w_confirmation, point( 2, s.win_height - 2 ), dummy, c_light_gray, sctxt );
    s.btn_map.emplace( s.option_count + 5, inclusive_rectangle<point>(
                           point( 2, s.win_height - 2 ), point( 2 + utf8_width( sctxt, true ), s.win_height - 2 ) ) );
    wnoutrefresh( s.w_confirmation );
}

void handle_worldgen_basic_mouse( worldgen_basic_state &s, std::string &action )
{
    const std::optional<point> coord = s.ctxt.get_coordinates_text( s.w_confirmation );
    if( !coord ) {
        return;
    }
    const int orig_opt = s.sel_opt;
    const bool found = run_for_point_in<int, point>( s.btn_map, *coord,
    [&s]( const std::pair<int, inclusive_rectangle<point>> &p ) {
        s.sel_opt = p.first;
    } ) > 0;
    if( found && action == "SELECT" ) {
        if( s.sel_opt == s.option_count + 4 ) {
            action = "ADVANCED_SETTINGS";
        } else if( s.sel_opt == s.option_count + 5 ) {
            action = "PICK_MODS";
        } else {
            action = "CONFIRM";
            run_for_point_in<int, point>( s.slider_inc_map, *coord,
            [&action]( const std::pair<int, inclusive_rectangle<point>> &p ) {
                action = p.first % 2 == 0 ? "LEFT" : "RIGHT";
            } );
        }
    }
    if( s.sel_opt > s.option_count + 3 ) {
        s.sel_opt = orig_opt;
    }
}

std::optional<int> handle_worldgen_basic_confirm(
    worldgen_basic_state &s, const std::function<std::string()> &pick_random_name )
{
    if( s.sel_opt == 0 ) {
        const std::optional<std::string> ret = prompt_world_name( _( "World name:" ), s.worldname );
        if( !ret.value_or( "" ).empty() ) {
            s.world->world_name = s.worldname = ret.value();
        }
    } else if( s.sel_opt == 1 ) {
        s.world->WORLD_OPTIONS.at( map_generation_id ).setNext();
    } else if( s.sel_opt == s.option_count + 1 ) {
        if( s.worldname.empty() ) {
            s.noname = true;
            s.ui.invalidate_ui();
            if( !query_yn( _( "Are you SURE you're finished?  World name will be randomly generated." ) ) ) {
                s.noname = false;
                return std::nullopt;
            }
            s.noname = false;
            s.world->world_name = pick_random_name();
            if( !s.wf.valid_worldname( s.world->world_name ) ) {
                return std::nullopt;
            }
            return 1;
        }
        if( s.wf.valid_worldname( s.worldname ) && query_yn( _( "Are you SURE you're finished?" ) ) ) {
            s.world->world_name = s.worldname;
            return 1;
        }
    } else if( s.sel_opt == s.option_count + 2 &&
               query_yn( _( "Are you sure you want to reset this world?" ) ) ) {
        s.world->WORLD_OPTIONS = get_options().get_world_defaults();
        s.world->world_saves.clear();
        s.world->active_mod_order = world_generator->get_mod_manager().get_default_mods();
        s.wg_slevels = s.wg_slvl_default;
        s.custom_opts = false;
    } else if( s.sel_opt == s.option_count + 3 ) {
        for( int i = 0; i < static_cast<int>( s.wg_sliders.size() ); i++ ) {
            s.wg_slevels[i] = s.wg_sliders[i]->random_level();
        }
    }
    return std::nullopt;
}

void handle_worldgen_basic_leftright( worldgen_basic_state &s, const std::string &action )
{
    if( s.sel_opt == 1 ) {
        options_manager::cOpt &map_mode = s.world->WORLD_OPTIONS.at( map_generation_id );
        action == "LEFT" ? map_mode.setPrev() : map_mode.setNext();
        return;
    }
    if( s.sel_opt > 1 && s.sel_opt <= s.option_count ) {
        if( s.custom_opts && query_yn( _( "Currently using customized advanced options.  "
                                          "Reset world options to defaults?" ) ) ) {
            reset_preset_options( s.world );
            s.wg_slevels = s.wg_slvl_default;
            s.custom_opts = false;
            return;
        }
        if( s.custom_opts ) {
            return;
        }
        const int lvl = s.wg_slevels[s.sel_opt - 2] + ( action == "LEFT" ? -1 : 1 );
        s.wg_slevels[s.sel_opt - 2] = clamp<int>(
                                          lvl, 0, s.wg_sliders[s.sel_opt - 2]->count() - 1 );
        s.wg_sliders[s.sel_opt - 2]->apply_opts(
            s.wg_slevels[s.sel_opt - 2], s.world->WORLD_OPTIONS );
        return;
    }
    if( s.sel_opt > s.option_count ) {
        if( action == "LEFT" && s.sel_opt > s.option_count + 1 ) {
            s.sel_opt--;
        } else if( action == "RIGHT" && s.sel_opt < s.option_count + 3 ) {
            s.sel_opt++;
        }
    }
}

} // namespace

int worldfactory_ui::show_worldgen_basic( worldfactory &wf, WORLD *world )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        return ccb::legacy_frontends::menus::worldfactory_detail::run_android_worldgen_basic(
                   world,
        [&wf]() {
            return wf.pick_random_name();
        },
        [&wf]( const std::string & name ) {
            return wf.valid_worldname( name );
        },
        [&wf, world]() {
            const int width = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
            const int offset_x = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - width ) / 2 : 0;
            const catacurses::window bridge = catacurses::newwin( TERMY, width, point( offset_x, 0 ) );
            show_worldgen_tab_modselection( wf, bridge, world, false );
        } );
    }
#endif

    ui_adaptor ui;
    input_context ctxt( "WORLDGEN_CONFIRM_DIALOG" );
    ctxt.register_action( "WORLDGEN_CONFIRM.QUIT" );
    ctxt.register_action( "PICK_RANDOM_WORLDNAME" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "PICK_MODS" );
    ctxt.register_action( "ADVANCED_SETTINGS" );
    ctxt.register_action( "FINALIZE" );
    ctxt.register_action( "RANDOMIZE" );
    ctxt.register_action( "RESET" );
    ctxt.register_leftright();
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );

    worldgen_basic_state state{
        wf, world, catacurses::window(), ui,
        point( 3 + utf8_width( _( "World name:" ) ), 1 ), ctxt
    };
    state.worldname = world->world_name;

    const auto init_windows = [&]( ui_adaptor & adaptor ) {
        state.recalc_startpos = true;
        const int iMinScreenWidth = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
        const int iOffsetX = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - iMinScreenWidth ) / 2 : 0;
        state.w_confirmation = catacurses::newwin( TERMY, iMinScreenWidth, point( iOffsetX, 0 ) );
        state.win_height = getmaxy( state.w_confirmation );
        state.content_height = state.win_height - state.namebar_pos.y - 10;
        adaptor.position_from_window( state.w_confirmation );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    for( const option_slider &osl : option_slider::get_all() ) {
        if( osl.context() == "WORLDGEN" ) {
            state.wg_sliders.emplace_back( osl.id );
            state.wg_slevels.emplace_back( osl.default_level() );
        }
    }
    state.wg_slvl_default = state.wg_slevels;
    state.option_count = static_cast<int>( state.wg_sliders.size() ) + 1;

    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_worldgen_basic_screen( state );
    } );

    do {
        ui_manager::redraw();
        state.recalc_startpos = false;
        std::string action = ctxt.handle_input();
        if( action == "MOUSE_MOVE" || action == "SELECT" ) {
            handle_worldgen_basic_mouse( state, action );
        }
        if( action == "FINALIZE" ) {
            action = "CONFIRM";
            state.sel_opt = state.option_count + 1;
            ui_manager::redraw();
        } else if( action == "RESET" ) {
            action = "CONFIRM";
            state.sel_opt = state.option_count + 2;
            ui_manager::redraw();
        } else if( action == "RANDOMIZE" ) {
            action = "CONFIRM";
            state.sel_opt = state.option_count + 3;
        }

        if( action == "CONFIRM" ) {
            if( const std::optional<int> done = handle_worldgen_basic_confirm(
            state, [&wf]() {
            return wf.pick_random_name();
            } ) ) {
                return *done;
            }
        } else if( navigate_ui_list( action, state.sel_opt, 1, state.option_count + 2, true ) ) {
            state.recalc_startpos = true;
        } else if( action == "LEFT" || action == "RIGHT" ) {
            handle_worldgen_basic_leftright( state, action );
        } else if( action == "PICK_MODS" ) {
            show_worldgen_tab_modselection( wf, state.w_confirmation, world, false );
        } else if( action == "ADVANCED_SETTINGS" ) {
            const options_manager::options_container WOPTIONS_OLD = world->WORLD_OPTIONS;
            show_worldgen_tab_options( state.w_confirmation, world, false );
            for( const auto &iter : WOPTIONS_OLD ) {
                if( iter.second != world->WORLD_OPTIONS[iter.first] ) {
                    state.custom_opts = true;
                    break;
                }
            }
        } else if( action == "PICK_RANDOM_WORLDNAME" ) {
            world->world_name = state.worldname = wf.pick_random_name();
        } else if( action == "WORLDGEN_CONFIRM.QUIT" &&
                   query_yn( _( "Do you want to abort World Generation?" ) ) ) {
            world->world_name = state.worldname;
            return -999;
        }
    } while( true );
}
