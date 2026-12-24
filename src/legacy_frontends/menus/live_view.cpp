#include "legacy_frontends/menus/live_view.h"

#include <algorithm> // min & max
#include <memory>
#include <optional>
#include <string>

#include "domains/systems/cached_options.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "game.h"
#include "legacy_frontends/menus/game_tile_info_ui.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/ui_manager.h"

namespace
{

constexpr int START_LINE = 1;
constexpr int MIN_BOX_HEIGHT = 3;

} //namespace

live_view::live_view() = default;
live_view::~live_view() = default;

void live_view::init()
{
    hide();
}

bool live_view::hide()
{
    const bool was_enabled = ui != nullptr;
    ui = nullptr;
    return was_enabled;
}

bool live_view::show( const tripoint &p, const std::optional<point> subtile )
{
    map &here = get_map();
    const time_point now = calendar::now( here.world() );
    const std::uint64_t seen_gen = here.seen_generation();
    const bool changed = !ui || mouse_position != p || mouse_subtile != subtile ||
                         last_turn != now || last_seen_gen != seen_gen;
    if( !changed ) {
        return false;
    }

    mouse_position = p;
    mouse_subtile = subtile;
    last_turn = now;
    last_seen_gen = seen_gen;
    if( !ui ) {
        ui = std::make_unique<ui_adaptor>();
        ui->on_screen_resize( [this, &here]( ui_adaptor & ui ) {
            panel_manager &mgr = panel_manager::get_manager();
            const bool sidebar_right = get_option<std::string>( "SIDEBAR_POSITION" ) == "right";
            const int width = sidebar_right ? mgr.get_width_right() : mgr.get_width_left();

            const int max_height = pixel_minimap_option ? TERMY / 2 : TERMY;
            const int line_limit = max_height - 2;
            const visibility_variables &cache = here.get_visibility_variables_cache();
            int line_out = START_LINE;
            // HACK: using dummy window to get the window height without refreshing.
            win = catacurses::newwin( 1, width, point::zero );
            game_tile_info_ui::pre_print_all_tile_info( *g, tripoint_bub_ms( mouse_position ), win, line_out,
                    line_limit, cache, mouse_subtile );
            const int live_view_box_height = std::min( max_height, std::max( line_out + 2, MIN_BOX_HEIGHT ) );

            win = catacurses::newwin( live_view_box_height, width,
                                      point( sidebar_right ? TERMX - width : 0, 0 ) );
            ui.position_from_window( win );
        } );
        ui->on_redraw( [this, &here]( const ui_adaptor & ) {
            werase( win );
            const visibility_variables &cache = here.get_visibility_variables_cache();
            int line_out = START_LINE;
            game_tile_info_ui::pre_print_all_tile_info( *g, tripoint_bub_ms( mouse_position ), win, line_out,
                    getmaxy( win ) - 2, cache, mouse_subtile );
            draw_border( win );
            center_print( win, 0, c_white, _( "< <color_green>Mouse view</color> >" ) );
            wnoutrefresh( win );
        } );
    }
    // Always mark ui for resize as the required box height may have changed.
    ui->mark_resize();
    return true;
}

void live_view::refresh_if_enabled( const map &here )
{
    if( !ui ) {
        return;
    }
    const time_point now = calendar::now( here.world() );
    const std::uint64_t seen_gen = here.seen_generation();
    if( last_turn != now || last_seen_gen != seen_gen ) {
        last_turn = now;
        last_seen_gen = seen_gen;
        ui->mark_resize();
    }
}

bool live_view::is_enabled()
{
    return ui != nullptr;
}
