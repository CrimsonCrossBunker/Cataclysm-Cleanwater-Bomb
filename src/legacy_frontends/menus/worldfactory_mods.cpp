#include "legacy_frontends/worldfactory_ui.h"
#include "legacy_frontends/menus/worldfactory_internal.h"
#include "legacy_frontends/menus/worldfactory_mods_imgui.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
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
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

namespace
{

using ccb::legacy_frontends::menus::worldfactory_detail::make_mod_ui;

void build_mod_category_map( worldfactory &wf, const std::vector<mod_id> &mods,
                             std::map<int, std::string> &category_map, size_t &total_lines,
                             bool &first_line_is_category )
{
    int category_sort_num = 0;
    std::string last_category;
    category_map[0] = last_category;
    for( size_t i = 0; i < mods.size(); ++i ) {
        std::string category_name = _( "MISSING MODS" );
        if( const MOD_INFORMATION *const mod_info = wf.get_mod_manager().find_mod( mods[i] ) ) {
            category_name = mod_info->obsolete ? _( "OBSOLETE MODS" ) :
                            mod_info->category.second.translated();
        }
        if( last_category != category_name ) {
            last_category = category_name;
            category_map[i + category_sort_num++] = last_category;
            total_lines++;
            if( i == 0 ) {
                first_line_is_category = true;
            }
        }
    }
}

void draw_mod_shift_indicator( worldfactory &wf, const catacurses::window &w_shift,
                               const std::vector<mod_id> &mods, const size_t pos,
                               const int y )
{
    if( !w_shift ) {
        return;
    }
    std::string shift_display = make_mod_ui( wf ).can_shift_up( pos, mods ) ?
                                "<color_blue>+</color> " : "<color_dark_gray>+</color> ";
    shift_display += make_mod_ui( wf ).can_shift_down( pos, mods ) ?
                     "<color_blue>-</color>" : "<color_dark_gray>-</color>";
    trim_and_print( w_shift, point( 1, 2 + y ), 3, c_white, shift_display );
}

void draw_mod_row( worldfactory &wf, const catacurses::window &w,
                   const catacurses::window &w_shift, const std::vector<mod_id> &mods,
                   const std::vector<mod_id> &potential_conflicts,
                   const std::vector<mod_id>::const_iterator iter,
                   const int y, const int wwidth, const bool is_cursor,
                   const bool is_active_list, std::map<int, inclusive_rectangle<point>> &ent_map )
{
    if( is_cursor ) {
        mvwprintz( w, point( 1, y ), is_active_list ? c_yellow : c_blue, ">> " );
    }
    const mod_id &mod_entry_id = *iter;
    const MOD_INFORMATION *const mod_info = wf.get_mod_manager().find_mod( mod_entry_id );
    std::string mod_entry_name;
    nc_color mod_entry_color = c_white;
    if( mod_info != nullptr ) {
        mod_entry_name = mod_info->name();
        if( mod_info->obsolete ) {
            mod_entry_color = c_dark_gray;
        }
    } else {
        mod_entry_color = c_light_red;
        mod_entry_name = _( "N/A" );
    }
    const bool hide_core_id = !debug_mode && mod_info != nullptr &&
                              ( mod_info->core || mod_entry_id.str() == "ccb" ||
                                mod_entry_id.str() == "Migrated_Core" );
    if( !hide_core_id ) {
        mod_entry_name += string_format( _( " [%s]" ), mod_entry_id.str() );
    }
    if( const std::optional<mod_id> conflict =
            make_mod_ui( wf ).find_mod_conflict( mod_entry_id, potential_conflicts ) ) {
        const MOD_INFORMATION *const conflict_info = wf.get_mod_manager().find_mod( *conflict );
        mod_entry_name += string_format( _( " --- conflicts with %s" ),
                                         conflict_info ? conflict_info->name() : conflict->c_str() );
        mod_entry_color = c_pink;
    }
    trim_and_print( w, point( 4, y ), wwidth, mod_entry_color, mod_entry_name );
    const size_t pos = static_cast<size_t>( std::distance( mods.begin(), iter ) );
    ent_map.emplace( static_cast<int>( pos ),
                     inclusive_rectangle<point>( point( 1, y ), point( 3 + wwidth, y ) ) );
    draw_mod_shift_indicator( wf, w_shift, mods, pos, y );
}

#if defined(__ANDROID__)
void show_active_world_mods_android( worldfactory &wf, const std::vector<mod_id> &world_mods )
{
    using namespace ccb::legacy_frontends::menus::worldfactory_detail;
    adaptive_mod_imgui viewer;
    input_context imgui_ctxt( "DEFAULT" );
    imgui_ctxt.register_action( "QUIT" );
    int selected = world_mods.empty() ? -1 : 0;
    while( true ) {
        selected = world_mods.empty() ? -1 :
                   clamp( selected, 0, static_cast<int>( world_mods.size() ) - 1 );
        adaptive_mod_snapshot snapshot;
        snapshot.title = _( "Active world mods" );
        snapshot.read_only = true;
        snapshot.selected_active = selected;
        for( const mod_id &mod : world_mods ) {
            adaptive_mod_entry_snapshot entry;
            const MOD_INFORMATION *const mod_info = wf.get_mod_manager().find_mod( mod );
            entry.name = mod_info ? mod_info->name() : mod.c_str();
            entry.category = mod_info ? mod_info->category.second.translated() : _( "Missing mod" );
            entry.warning = mod_info == nullptr;
            snapshot.active.push_back( std::move( entry ) );
        }
        if( selected >= 0 ) {
            if( const MOD_INFORMATION *const selected_info =
                    wf.get_mod_manager().find_mod( world_mods[selected] ) ) {
                snapshot.description = remove_color_tags(
                                           make_mod_ui( wf ).get_information( selected_info ) );
            }
        }
        viewer.set_snapshot( std::move( snapshot ) );
        ui_manager::redraw();
        const std::optional<adaptive_mod_action> action = viewer.take_action();
        if( action ) {
            if( action->type == adaptive_mod_action_type::select_active ) {
                selected = action->index;
            } else if( action->type == adaptive_mod_action_type::close ) {
                return;
            }
        } else if( imgui_ctxt.handle_input() == "QUIT" ) {
            return;
        }
    }
}
#endif

} // namespace

std::map<int, inclusive_rectangle<point>> worldfactory_ui::draw_mod_list(
    worldfactory &wf, const catacurses::window &w, int &start, size_t cursor,
    const std::vector<mod_id> &mods, bool is_active_list,
    const std::string &text_if_empty, const catacurses::window &w_shift,
    bool recalc_start, const std::vector<mod_id> &potential_conflicts )
{
    werase( w );
    werase( w_shift );

    std::map<int, inclusive_rectangle<point>> ent_map;
    const int iMaxRows = getmaxy( w );
    size_t iModNum = mods.size();
    size_t iActive = cursor;
    bool first_line_is_category = false;

    if( mods.empty() ) {
        center_print( w, 0, c_red, text_if_empty );
    } else {
        std::map<int, std::string> mSortCategory;
        build_mod_category_map( wf, mods, mSortCategory, iModNum, first_line_is_category );

        const int wwidth = getmaxx( w ) - 1 - 3;
        unsigned int iNum = 0;
        for( size_t i = 0; i <= iActive; i++ ) {
            if( !mSortCategory[i].empty() ) {
                iActive++;
            }
        }
        if( recalc_start ) {
            calcStartPos( start, iActive, iMaxRows, iModNum );
        }
        for( int i = 0; i < start; i++ ) {
            if( !mSortCategory[i].empty() ) {
                iNum++;
            }
        }
        const int larger = ( iMaxRows > static_cast<int>( iModNum ) ) ?
                           static_cast<int>( iModNum ) : iMaxRows;
        for( auto iter = mods.begin(); iter != mods.end(); iNum++ ) {
            bool bKeepIter = false;
            if( iNum >= static_cast<size_t>( start ) && iNum < static_cast<size_t>( start ) + larger ) {
                if( !mSortCategory[iNum].empty() ) {
                    bKeepIter = true;
                    trim_and_print( w, point( 1, iNum - start ), wwidth, c_magenta,
                                    mSortCategory[iNum] );
                } else {
                    draw_mod_row( wf, w, w_shift, mods, potential_conflicts, iter,
                                  iNum - start, wwidth, iNum == iActive, is_active_list, ent_map );
                }
            }
            if( !bKeepIter ) {
                ++iter;
            }
        }
    }

    const int sb_pos = ( first_line_is_category && iActive == 1 ) ? 0 : static_cast<int>( iActive );
    draw_scrollbar( w, sb_pos, iMaxRows, static_cast<int>( iModNum ), point::zero );
    wnoutrefresh( w );
    wnoutrefresh( w_shift );
    return ent_map;
}

void worldfactory_ui::show_active_world_mods( worldfactory &wf,
        const std::vector<mod_id> &world_mods )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        show_active_world_mods_android( wf, world_mods );
        return;
    }
#endif

    ui_adaptor ui;
    catacurses::window w_border;
    catacurses::window w_mods;
    std::map<int, inclusive_rectangle<point>> ent_map;
    bool recalc_start = false;

    const auto init_windows = [&]( ui_adaptor & adaptor ) {
        recalc_start = true;
        const int iMinScreenWidth = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
        const int iOffsetX = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - iMinScreenWidth ) / 2 : 0;
        w_border = catacurses::newwin( TERMY - 11, iMinScreenWidth, point( iOffsetX, 4 ) );
        w_mods = catacurses::newwin( TERMY - 13, iMinScreenWidth - 1, point( iOffsetX, 5 ) );
        adaptor.position_from_window( w_border );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    int start = 0;
    int cursor = 0;
    const size_t num_mods = world_mods.size();

    input_context ctxt( "DEFAULT" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "SEC_SELECT" );

    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_border( w_border, BORDER_COLOR, _( "Active world mods" ) );
        wnoutrefresh( w_border );
        ent_map = draw_mod_list( wf, w_mods, start, static_cast<size_t>( cursor ), world_mods,
                                 true, _( "--NO ACTIVE MODS--" ), catacurses::window(), recalc_start );
        wnoutrefresh( w_mods );
    } );

    while( true ) {
        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        const int recmax = static_cast<int>( num_mods );
        const int scroll_rate = recmax > 20 ? 10 : 3;

        if( !world_mods.empty() && action == "MOUSE_MOVE" ) {
            if( const std::optional<point> coord = ctxt.get_coordinates_text( w_mods ) ) {
                run_for_point_in<int, point>( ent_map, *coord,
                [&cursor]( const std::pair<int, inclusive_rectangle<point>> &p ) {
                    cursor = p.first;
                } );
            }
        }

        if( navigate_ui_list( action, cursor, scroll_rate, recmax, true ) ) {
            recalc_start = true;
        } else if( action == "QUIT" || action == "CONFIRM" ||
                   action == "SELECT" || action == "SEC_SELECT" ) {
            break;
        }
    }
}
